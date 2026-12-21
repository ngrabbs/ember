"""Linked LC3103 source, synthetic identity and modeled STM32 peripherals.

Requires Unicorn 2 and arm-none-eabi-nm. No physical flash, CAN or serial I/O.
"""
from pathlib import Path
import re
import struct
import subprocess
import sys

from unicorn import UC_HOOK_MEM_READ
from engineering_a_arm import (Board, GPIOA, GPIOB, CCCR, NBTP, PSR, IR, TXBRP,
                               TXBAR, TXBTO, TXBCF, DAR, INIT, IDLE, F0, RX0,
                               TX, TICK, RCC_CR, CR, FLASH, OPTR, SIZE)

RSTR, UART, RX, TXD = 0x4002102c, 0x4000501c, 0x40005024, 0x40005028
CSR, ECR, RESET, PEA = 0x40021060, PSR - 4, 0x1000, 1 << 21
UID = bytes.fromhex('112233445566778899aabbcc')
PAGE = 0x08003800
HEADER = b'BQ02SRC\x01'
ONE_ACK_ERROR = 0x10008  # CEL 1, REC 0, TEC 8


def marker(boot):
    word = 0x42510000 | boot
    return struct.pack('<II', word, word ^ 0xffffffff)


class Source(Board):
    def __init__(self, build, scenario, identity=UID, *, page=HEADER, reset=1 << 27):
        nm = subprocess.check_output(['arm-none-eabi-nm', build/'lc3103-probe.elf'], text=True)
        symbols = {p[2]: int(p[0], 16) for p in map(str.split, nm.splitlines()) if len(p) == 3}
        image = (build/'lc3103-probe.bin').read_bytes()
        assert symbols['_probe_boot'] == PAGE and len(image) <= PAGE - FLASH
        assert {s for s in symbols if s.startswith('HAL_FLASH_')} == {
            'HAL_FLASH_Unlock', 'HAL_FLASH_Program', 'HAL_FLASH_Lock'}
        self.scenario = scenario
        self.uart = ''
        self.frames = []
        self.writes = []
        self.tick = 100
        self.submitted = None
        self.ready = False
        self.injected = False
        self.fault_armed = True
        self.psr, self.ecr = IDLE, 0
        super().__init__(image, symbols, identity, b'')
        self.cpu.mem_write(PAGE, page)
        self.put(CSR, reset)
        if scenario == 'swap':
            self.put(OPTR, 0)
        if scenario == 'size':
            self.put(SIZE, 128)
        if scenario == 'ecc':
            self.put(0x40022018, 1 << 30)
        data = self.cpu.mem_read(symbols['_sidata'], symbols['_edata'] - symbols['_sdata'])
        self.cpu.mem_write(symbols['_sdata'], bytes(data))
        for address in (TICK, RX, TXBRP, ECR, PSR, GPIOA + 0x10, PAGE + 8):
            self.cpu.hook_add(UC_HOOK_MEM_READ, self.read, begin=address, end=address)
        self.put(UART, 0x80)
        self.call('source_init')
        self.idle()
        assert not self.frames and ('PA12', 2) not in self.trace
        assert self.get(CR) & (1 << 31)
        assert self.get(PAGE) == int.from_bytes(page[:4].ljust(4, b'\xff'), 'little')
        self.tick += 2000000

    def idle(self):
        assert self.get(GPIOA) >> 24 & 3 == 1 and self.get(GPIOB) >> 2 & 3 == 1
        assert self.get(GPIOA + 0x10) & (1 << 12) and self.get(GPIOB + 0x10) & 2
        assert self.get(RSTR) & RESET

    def read_status(self, *args):
        super().read_status(*args)
        if self.scenario == 'program-error' and self.writes:
            self.put(0x40022010, 1 << 3)

    def inject_reply(self):
        self.injected = True
        self.put(IR, self.get(IR) | 1)  # RF0N stays sticky after FIFO acknowledge
        self.put(F0, 2 if self.scenario == 'extra' else 1)
        self.put(RX0, 0x701 << 18)
        self.put(RX0 + 4, (7 if self.scenario == 'short' else 8) << 16)
        nonce = 2 if self.scenario == 'wrong' else 1
        boot = 41 if self.scenario == 'boot' else 42
        self.cpu.mem_write(RX0 + 8, struct.pack('>BBHI', 1, 1, nonce, boot))

    def written(self, cpu, access, address, size, value, context):
        super().written(cpu, access, address, size, value, context)
        if FLASH <= address < FLASH + 0x80000:
            assert PAGE + 8 <= address < PAGE + 2048 and self.get(CR) & 1
            assert self.get(address) == 0xffffffff
            self.writes.append(address)
        if address == TXD:
            self.uart += chr(value & 255)
        for gpio in (GPIOA, GPIOB):
            if address == gpio + 0x18:
                self.put(gpio + 0x10, value)  # BSRR set -> pad high
        if address == RSTR:
            self.ready = not value & RESET
            if self.ready:
                for reg in (TXBRP, TXBTO, TXBCF, IR, F0):
                    self.put(reg, 0)
                self.put(CCCR, INIT)
                self.psr, self.ecr = IDLE, 0
                self.submitted = None
                self.injected = False
        if address == TXBAR:
            assert value == 1 and self.submitted is None
            assert self.get(GPIOA) >> 24 & 3 == 2
            assert self.get(NBTP) == 0x02010c01
            assert self.get(CCCR) & 0x3ed == DAR, hex(self.get(CCCR))
            assert self.get(TX + 4) == 8 << 16
            if self.scenario == 'before':
                self.inject_reply()  # already queued when the request is written
            self.frames.append((self.get(TX) >> 18, bytes(cpu.mem_read(TX + 8, 8))))
            self.put(TXBRP, 1)
            self.submitted = self.tick
        if address == F0 + 4:  # FIFO acknowledge
            self.put(F0, 0)

    def advance(self):
        self.tick += 100 if self.submitted is not None else 10
        self.put(TICK, self.tick & 0xffffffff)
        if not self.ready:
            return
        if self.submitted is None:
            if self.scenario == 'busy':
                self.psr = 2 << 3
            elif self.scenario == 'timing':
                self.put(NBTP, 0)
            elif self.scenario == 'retry':
                self.put(CCCR, self.get(CCCR) & ~DAR)
            elif self.scenario == 'setup-crc' and not self.injected:
                self.put(IR, PEA)
                self.psr, self.ecr = IDLE | 6, 0x10100
                self.injected = True
            elif self.scenario == 'queued' and not self.injected:
                self.inject_reply()
        elif self.scenario == 'late-error':
            self.ecr, self.psr = 0x10108, IDLE | 6
        elif not self.injected and self.tick - self.submitted >= 300:
            if self.scenario in ('reply', 'wrong', 'short', 'extra', 'boot'):
                self.inject_reply()
            elif self.scenario == 'rx-crc':
                self.put(IR, PEA)
                self.psr, self.ecr = IDLE | 6, 0x10100
                self.injected = True

    def tx_event(self):
        if self.scenario in ('stuck', 'before'):
            return
        if self.scenario == 'pending':
            self.inject_reply()
            return
        if self.scenario == 'late':
            self.tick = self.submitted + 50000
        self.put(TXBRP, 0)
        counters = {'noack': ONE_ACK_ERROR, 'late-error': ONE_ACK_ERROR, 'mixed': 0x20108, 'multiple': 0x20008,
                    'rec': 0x10108, 'tec': 0x10010, 'no-log': 8, 'other': ONE_ACK_ERROR}
        if self.scenario in counters or self.scenario == 'arbitration':
            self.put(TXBCF, 1)
            if self.scenario != 'arbitration':
                self.put(IR, PEA)
                self.psr = IDLE | (5 if self.scenario == 'other' else 3)
                self.ecr = counters[self.scenario]
            return
        self.put(TXBTO, 1)
        if self.scenario == 'overflow':
            self.put(IR, 4)
        if self.scenario == 'simultaneous':
            self.inject_reply()

    def read(self, cpu, access, address, size, value, context):
        if address == RX:
            self.put(UART, 0x80)
        elif address == TICK:
            self.advance()
        elif address == ECR:
            self.put(ECR, self.ecr)
            self.ecr &= 0xffff  # CEL clears on read
        elif address == PSR:
            self.put(PSR, self.psr)
            self.psr |= 7  # LEC resets on read
        elif address == TXBRP and self.submitted is not None and self.get(TXBRP):
            self.tx_event()
        elif address == PAGE + 8 and self.scenario == 'readback' and self.writes:
            self.put(address, 0)
        elif address == GPIOA + 0x10 and self.fault_armed:
            if self.scenario == 'entry-low' or (self.scenario == 'shutdown-low' and self.frames):
                self.put(address, 0)
                self.fault_armed = False

    def line(self, text, error_at=-1):
        self.uart = ''
        for i, byte in enumerate((text + '\n').encode()):
            self.put(RX, byte)
            self.put(UART, 0xa0 | (8 if i == error_at else 0))
            self.call('source_poll')
        self.idle()
        return self.uart

    def code(self):
        line = self.line('status')
        code = re.search('SAFE code=([a-f0-9]{8})', line)
        assert code and int(code[1], 16), line
        return code[1]


def check_order(build):
    for scenario in ('queued', 'before', 'pending', 'simultaneous'):
        board = Source(build, scenario)
        line = board.line('discover ' + board.code() + ' 0000002a')
        expected = 'SETUP' if scenario == 'queued' else 'EARLY_RX'
        assert board.injected and len(board.frames) == int(scenario != 'queued')
        assert 'LOCKED code=00000000' in line and 'result=' + expected in line, (scenario, line)
        assert 'ack_seen=0 peer=00000000' in line
    print('PASS prequeued, pre-completion, pending and simultaneous replies rejected')


def check_diagnostics(build):
    for scenario in ('noack', 'mixed', 'multiple', 'rec', 'tec', 'no-log', 'late-error'):
        board = Source(build, scenario)
        line = board.line('pulse ' + board.code())
        assert 'ack_seen=0' in line and 'error_seen=1' in line and len(board.frames) == 1
        if scenario == 'noack':
            assert 'SAFE' in line and 'result=NO_ACK' in line, line
            assert 'tx_PSR=0000000b tx_ECR=00010008' in line
            assert 'first_PSR=0000000b first_ECR=00010008' in line
            assert ' PSR=0000000f ECR=00000008' in line
        else:
            assert 'LOCKED' in line and 'result=TX_UNCONFIRMED' in line, (scenario, line)
            if scenario == 'mixed':
                assert 'tx_ECR=00020108' in line and 'first_ECR=00020108' in line
    print('PASS isolated ACK error only, reject inconsistent counts and later errors')
    for scenario in ('setup-crc', 'rx-crc'):
        board = Source(build, scenario)
        line = board.line('discover ' + board.code() + ' 0000002a')
        assert 'LOCKED' in line and board.injected, (scenario, line)
        assert 'first_IR=00200000 first_PSR=0000000e first_ECR=00010100' in line, line
        if scenario == 'setup-crc':
            assert 'result=SETUP' in line and 'tx_sampled=0' in line and not board.frames
            assert ' PSR=0000000f ECR=00000100' in line
        else:
            assert 'result=RX_FAULT' in line and 'tx_sampled=1' in line and len(board.frames) == 1
            assert 'tx_IR=00000000 tx_PSR=0000000f tx_ECR=00000000' in line
        assert 'first_ECR=00010100' in board.line('status')
    print('PASS first CRC evidence preserved across destructive reads and later status')


def check_idle(build):
    for reg, value, mask in ((GPIOA, 2 << 24, 1), (GPIOA + 0x10, 0, 2),
                             (GPIOB, 0, 4), (GPIOB + 0x10, 0, 8), (RSTR, 0, 16)):
        board = Source(build, 'ack')
        cmd = 'pulse ' + board.code()
        board.put(reg, value)
        board.call('source_poll')  # no UART input
        board.idle()
        line = board.line(cmd)
        assert 'refused' in line and 'LOCKED code=00000000' in line and not board.frames, line
        board.put(RSTR, 0)
        assert f'idle_fault={mask:02x}' in board.line('status'), line
        assert ('PA12', 2) not in board.trace
    entry = Source(build, 'entry-low')
    assert 'LOCKED code=00000000' in entry.line('status') and not entry.writes
    board = Source(build, 'shutdown-low')
    line = board.line('pulse ' + board.code())
    assert 'LOCKED' in line and 'result=INHIBIT' in line and 'idle_fault=02' in line
    print('PASS inhibit readback on entry, idle drift, first fault latch and shutdown')


def check_boot(build):
    board = Source(build, 'ack')
    board.tick -= 2000000
    assert 'SAFE code=00000000 source_boot=0101' in board.line('status')
    board.tick += 2000000
    old = board.code()
    assert old == '01010001' and board.writes == [PAGE + 8, PAGE + 12]
    assert 'result=ACK\r' in board.line('pulse ' + old)
    page = bytes(board.cpu.mem_read(PAGE, 2048))
    assert page == HEADER + marker(0x101) + b'\xff' * 2032
    for reset in (1 << 27, 1 << 29):
        fresh = Source(build, 'ack', page=page, reset=reset)
        fresh.tick -= 2000000
        assert f'reset={reset:08x} SAFE code=00000000 source_boot=0102' in fresh.line('status')
        fresh.tick += 2000000
        assert fresh.code() == '01020001'
        assert 'refused' in fresh.line('pulse ' + old) and not fresh.frames
        assert 'result=ACK\r' in fresh.line('pulse ' + fresh.code())
        assert fresh.writes == [PAGE + 16, PAGE + 20]
    print('PASS identical console timing after cold and watchdog restarts, guard and no replay')
    full = HEADER + b''.join(marker(0x100 + i) for i in range(1, 256))
    assert Source(build, 'ack', page=full[:-8]).code() == '01ff0001'
    for page in (b'\xff' * 8, HEADER[:7] + b'\x00', HEADER[:7] + b'\xff',
                 HEADER + marker(0x101)[:4], HEADER + marker(0x201),
                 HEADER + b'\xff' * 8 + marker(0x102), full):
        board = Source(build, 'ack', page=page)
        assert 'LOCKED code=00000000' in board.line('status') and not board.writes
    for scenario in ('size', 'swap', 'ecc', 'program-error', 'readback'):
        board = Source(build, scenario)
        line = board.line('status')
        assert 'LOCKED code=00000000' in line and not board.frames, (scenario, line)
        assert len(board.writes) == (2 if scenario in ('program-error', 'readback') else 0)
    print('PASS boot page bounds, integrity, exhaustion, geometry, ECC and write failures')


def check(build):
    check_boot(build)
    check_idle(build)
    check_order(build)
    check_diagnostics(build)
    wrong = Source(build, 'ack', bytes(12))
    assert 'LOCKED code=00000000' in wrong.line('status') and not wrong.frames and not wrong.writes
    board = Source(build, 'ack')
    code = board.code()
    assert 'refused' in board.line('pulse ' + code, 3) and not board.frames
    assert 'refused' in board.line('pulse ' + code) and not board.frames
    board.put(RCC_CR, 0)
    assert 'LOCKED' in board.line('pulse ' + board.code()) and not board.frames
    print('PASS UID, clock and damaged console lockout')
    for fault in ('busy', 'timing', 'retry'):
        board = Source(build, fault)
        assert 'result=SETUP' in board.line('pulse ' + board.code()) and not board.frames
        assert ('PA12', 2) not in board.trace
    print('PASS busy bus, wrong sample timing and missing DAR inhibit')
    for scenario, expected in [('ack', 'ACK'), ('noack', 'NO_ACK'), ('arbitration', 'TX_UNCONFIRMED'),
                               ('other', 'TX_UNCONFIRMED'), ('late', 'TX_TIMEOUT'),
                               ('stuck', 'TX_TIMEOUT'), ('overflow', 'TX_FAULT')]:
        board = Source(build, scenario)
        cmd = 'pulse ' + board.code()
        line = board.line(cmd)
        assert 'result=' + expected + '\r' in line, (scenario, line)
        assert board.frames == [(0x310, b'BQ02\x00\x00\x00\x01')]
        assert ('ack_seen=1' in line) == (scenario == 'ack')
        assert ('LOCKED' in line) == (expected not in ('ACK', 'NO_ACK'))
        board.tick += 2100000
        assert 'refused' in board.line(cmd) and len(board.frames) == 1
        if scenario == 'noack':
            board.scenario = 'ack'
            assert 'result=ACK\r' in board.line('pulse ' + board.code())
            assert len(board.frames) == 2
    print('PASS one TX request, ACK distinction, deadlines, reset and no replay')
    for scenario, expected in [('ack', 'ACK_NO_REPLY'), ('reply', 'ACK_REPLY'),
                               ('wrong', 'BAD_REPLY'), ('boot', 'BAD_REPLY'), ('short', 'BAD_REPLY'), ('extra', 'BAD_REPLY')]:
        board = Source(build, scenario)
        board.tick = 0xfffff000
        line = board.line('discover ' + board.code() + ' 0000002a')
        assert 'result=' + expected + '\r' in line, (scenario, line)
        assert board.frames == [(0x700, bytes.fromhex('0101000100001000'))]
        assert ('peer=0000002a' in line) == (scenario == 'reply')
    print('PASS discovery, ACK without reply, malformed replies and timer wrap')


if __name__ == '__main__':
    check(Path(sys.argv[1]))
