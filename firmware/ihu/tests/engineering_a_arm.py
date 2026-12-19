"""Optional register tests against the linked Engineering A image and ST HAL.

Run with the build directory as the only argument. Requires Unicorn 2 and
arm-none-eabi-nm. No peripheral timing, actual flash or CAN wires are modeled.
"""
from pathlib import Path
import struct
import subprocess
import sys

from unicorn import Uc, UC_ARCH_ARM, UC_MODE_THUMB, UC_MODE_MCLASS, UC_HOOK_MEM_WRITE, UC_HOOK_MEM_READ
from unicorn.arm_const import UC_ARM_REG_SP, UC_ARM_REG_LR, UC_ARM_REG_R0, UC_ARM_REG_R1, UC_ARM_REG_R2, UC_ARM_REG_PC

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'engineering_a'))
from provision import Assignment, uid

# STM32G0B1 register offsets and masks from the pinned CMSIS device header.
GPIOA, GPIOB = 0x50000000, 0x50000400
CCCR, NBTP, PSR, IR, TXBRP, TXBAR = [0x40006400 + i for i in (0x18, 0x1c, 0x44, 0x50, 0xc8, 0xcc)]
INIT, MON, DAR = 1, 32, 64
FLASH, KEYR, SR, CR, OPTR = 0x08000000, 0x40022008, 0x40022010, 0x40022014, 0x40022020
UID, SIZE, RCC_CR = 0x1fff7590, 0x1fff75e0, 0x40021000
NODE, RETURN = 0x20018000, 0x08078000


class Board:
    def __init__(self, image, symbols, identity, record):
        self.symbols = symbols
        self.cpu = Uc(UC_ARCH_ARM, UC_MODE_THUMB | UC_MODE_MCLASS)
        self.trace = []
        for base, size in [(FLASH, 0x80000), (0x20000000, 0x20000), (0x1fff7000, 0x1000),
                           (0x40000000, 0x30000), (GPIOA, 0x1000)]:
            self.cpu.mem_map(base, size)
        self.cpu.mem_write(FLASH, image.ljust(0x80000, b'\xff'))
        self.cpu.mem_write(0x0807b000, record)
        self.cpu.mem_write(UID, struct.pack('<III', *struct.unpack('>III', identity)))
        self.put(SIZE, 512)
        self.put(OPTR, 1 << 20)
        self.put(CR, 1 << 31)
        self.put(RCC_CR, 1 << 10)
        self.put(CCCR, INIT)
        self.cpu.hook_add(UC_HOOK_MEM_WRITE, self.written)
        self.cpu.hook_add(UC_HOOK_MEM_READ, self.read_status, begin=SR, end=SR)

    def put(self, address, value):
        self.cpu.mem_write(address, struct.pack('<I', value))

    def get(self, address):
        return struct.unpack('<I', self.cpu.mem_read(address, 4))[0]

    def read_status(self, *args):
        self.put(SR, 0)  # successful flash operation with write-one-to-clear status

    def written(self, cpu, access, address, size, value, context):
        if address == KEYR and value == 0xcdef89ab:
            self.put(CR, 0)
        if address == GPIOA:
            assert self.get(GPIOA + 0x18) == 1 << 12  # last BSRR write preloaded TX high
            self.trace.append(('PA12', (value >> 24) & 3))
        elif address == GPIOB:
            assert self.get(GPIOB + 0x18) == 2
            assert (value >> 2) & 3 == 1
        elif address == CCCR and not value & INIT:
            self.trace.append(('start', value & MON))
        elif address == TXBAR:
            self.trace.append(('send', value))

    def call(self, symbol, arg1=0, arg2=0):
        for reg, value in [(UC_ARM_REG_SP, 0x20020000), (UC_ARM_REG_LR, RETURN | 1),
                           (UC_ARM_REG_R0, NODE), (UC_ARM_REG_R1, arg1), (UC_ARM_REG_R2, arg2)]:
            self.cpu.reg_write(reg, value)
        self.cpu.emu_start(self.symbols[symbol] | 1, RETURN, count=500000)
        assert self.cpu.reg_read(UC_ARM_REG_PC) == RETURN, symbol
        return self.cpu.reg_read(UC_ARM_REG_R0)

    def assert_silent(self):
        assert self.get(GPIOA) >> 24 & 3 == 1
        assert self.get(GPIOA + 0x18) == 1 << 12 and self.get(GPIOB + 0x18) == 2
        assert not self.call('ea_send_probe', 1, 3000)


def check(directory):
    elf = directory / 'ihu-engineering-a.elf'
    lines = subprocess.check_output(['arm-none-eabi-nm', elf], text=True).splitlines()
    symbols = {parts[2]: int(parts[0], 16) for parts in map(str.split, lines) if len(parts) == 3}
    image = elf.with_suffix('.bin').read_bytes()
    assert len(image) <= 492 * 1024
    assert symbols['_assignment'] == 0x0807b000 and symbols['_journal'] == 0x0807c000
    pair = Assignment(42, 1, uid('0123456789abcdeffedcba98'), uid('112233445566778899aabbcc'), 'A')
    for record in (b'', pair.record('B')):
        board = Board(image, symbols, pair.a, record)
        board.call('ea_board_start')
        board.assert_silent()
        assert all(event == ('PA12', 1) for event in board.trace)
        assert board.get(0x0807c000) == 0xffffffff
    for config in (pair, pair.transfer('A')):
        for node, identity in [('A', pair.a), ('B', pair.b)]:
            board = Board(image, symbols, identity, config.record(node))
            board.call('ea_board_start')
            assert board.get(0x0807c000) == (config.revision << 12) | ((node == 'B') << 11)
            assert board.get(CR) & (1 << 31)
            assert board.get(NBTP) == 0x02010c01 and board.get(CCCR) & DAR
            if config.primary == node:
                assert board.trace[-2:] == [('start', 0), ('PA12', 2)]
                assert ('PA12', 2) not in board.trace[:-1]
                assert board.call('ea_send_probe', 1, 0) and board.trace[-1] == ('send', 1)
                board.put(PSR, 0x80)  # bus-off
            else:
                assert board.trace[-1] == ('start', MON) and ('PA12', 2) not in board.trace
                board.assert_silent()
                board.put(CCCR, board.get(CCCR) & ~MON)  # lost monitoring mode
            board.call('ea_poll', 100)
            board.assert_silent()
            board.put(PSR, 0)
            board.assert_silent()
    for register, value in ((NBTP, 0), (IR, 4), (TXBRP, 1), (RCC_CR, 0)):
        board = Board(image, symbols, pair.a, pair.record('A'))
        board.call('ea_board_start')
        board.put(register, value)
        board.call('ea_poll', 1000)
        board.assert_silent()
    print('PASS Engineering A ARM startup, pin ordering, role transfer and fault inhibition')


if __name__ == '__main__':
    check(Path(sys.argv[1]))
