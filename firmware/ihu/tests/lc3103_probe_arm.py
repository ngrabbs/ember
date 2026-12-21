"""Exercise the linked LC3103 source with a synthetic UID and modeled FDCAN events.

Requires Unicorn 2 and arm-none-eabi-nm. No hardware timing or ACK is verified.
"""
from pathlib import Path
import re
import struct
import subprocess
import sys

from unicorn import UC_HOOK_MEM_READ
from engineering_a_arm import (Board, GPIOA, GPIOB, CCCR, NBTP, PSR, IR, TXBRP,
                               TXBAR, TXBTO, TXBCF, DAR, INIT, IDLE, F0, RX0,
                               TX, TICK, RCC_CR)

RSTR, UART, RX, TXD = 0x4002102c, 0x4000501c, 0x40005024, 0x40005028
UID = bytes.fromhex('112233445566778899aabbcc')


class Source(Board):
    def __init__(self, build, scenario, identity=UID):
        nm = subprocess.check_output(['arm-none-eabi-nm', build/'lc3103-probe.elf'], text=True)
        symbols = {p[2]: int(p[0], 16) for p in map(str.split, nm.splitlines()) if len(p) == 3}
        self.scenario = scenario
        self.uart = ''
        self.frames = []
        self.tick = 100
        self.submitted = None
        self.ready = False
        super().__init__((build/'lc3103-probe.bin').read_bytes(), symbols, identity, b'')
        # C startup data copy. Board supplies zero-initialized SRAM.
        data = self.cpu.mem_read(symbols['_sidata'], symbols['_edata'] - symbols['_sdata'])
        self.cpu.mem_write(symbols['_sdata'], bytes(data))
        self.cpu.hook_add(UC_HOOK_MEM_READ, self.read, begin=TICK, end=TICK)
        self.cpu.hook_add(UC_HOOK_MEM_READ, self.read, begin=RX, end=RX)
        self.cpu.hook_add(UC_HOOK_MEM_READ, self.read, begin=TXBRP, end=TXBRP)
        self.put(UART, 0x80)
        self.call('source_init')
        self.idle()
        assert not self.frames and ('PA12', 2) not in self.trace

    def idle(self):
        assert self.get(GPIOA) >> 24 & 3 == 1 and self.get(GPIOB) >> 2 & 3 == 1
        assert self.get(RSTR) & 0x1000

    def written(self, cpu, access, address, size, value, context):
        super().written(cpu, access, address, size, value, context)
        if address == TXD:
            self.uart += chr(value & 255)
        if address == RSTR and not value & 0x1000:
            for reg in (TXBRP, TXBTO, TXBCF, IR, F0, 0x40006440):
                self.put(reg, 0)
            self.put(CCCR, INIT)
            self.put(PSR, IDLE)
            self.ready = True
            self.submitted = None
        if address == TXBAR:
            assert value == 1 and self.submitted is None
            assert self.get(GPIOA) >> 24 & 3 == 2
            # CCE auto-clear is not modeled. Check normal mode, DAR, Classic, no BRS.
            assert self.get(NBTP) == 0x02010c01
            assert self.get(CCCR) & 0x3e9 == DAR, hex(self.get(CCCR))
            assert self.get(TX + 4) == 8 << 16
            self.frames.append((self.get(TX) >> 18, bytes(cpu.mem_read(TX + 8, 8))))
            self.put(TXBRP, 1)
            self.submitted = self.tick
        if address == F0 + 4:  # FIFO acknowledge
            self.put(F0, 0)

    def read(self, cpu, access, address, size, value, context):
        if address == RX:
            self.put(UART, 0x80)
        elif address == TICK:
            self.tick += 100 if self.submitted is not None else 10
            self.put(TICK, self.tick & 0xffffffff)
            if self.ready and not self.frames:
                if self.scenario == 'busy':
                    self.put(PSR, 2 << 3)
                elif self.scenario == 'timing':
                    self.put(NBTP, 0)
                elif self.scenario == 'retry':
                    self.put(CCCR, self.get(CCCR) & ~DAR)
        elif address == TXBRP and self.submitted is not None and self.get(TXBRP):
            if self.scenario == 'stuck':
                return
            if self.scenario == 'late':
                self.tick = self.submitted + 50000
            self.put(TXBRP, 0)
            if self.scenario in ('noack', 'arbitration', 'other'):
                self.put(TXBCF, 1)
                if self.scenario != 'arbitration':
                    self.put(IR, 1 << 21)
                    self.put(PSR, IDLE | (3 if self.scenario == 'noack' else 5))
                    self.put(0x40006440, 8)
                return
            self.put(TXBTO, 1)
            if self.scenario == 'overflow':
                self.put(IR, 4)
            if self.scenario in ('reply', 'wrong', 'short', 'extra', 'boot'):
                self.put(F0, 2 if self.scenario == 'extra' else 1)
                self.put(RX0, 0x701 << 18)
                self.put(RX0 + 4, (7 if self.scenario == 'short' else 8) << 16)
                nonce = 2 if self.scenario == 'wrong' else 1
                cpu.mem_write(RX0 + 8, struct.pack('>BBHI', 1, 1, nonce, 41 if self.scenario == 'boot' else 42))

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


def check(build):
    wrong = Source(build, 'ack', bytes(12))
    assert 'LOCKED code=00000000' in wrong.line('status') and not wrong.frames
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
