"""Optional register tests against the linked Engineering A image and ST HAL.

Run with the build directory as the only argument. Requires Unicorn 2 and
arm-none-eabi-nm. No peripheral timing, actual flash or CAN wires are modeled.
"""
from pathlib import Path
import struct
import subprocess
import sys

from unicorn import Uc, UC_ARCH_ARM, UC_MODE_THUMB, UC_MODE_MCLASS, UC_HOOK_CODE, UC_HOOK_MEM_WRITE, UC_HOOK_MEM_READ
from unicorn.arm_const import UC_ARM_REG_SP, UC_ARM_REG_LR, UC_ARM_REG_R0, UC_ARM_REG_R1, UC_ARM_REG_R2, UC_ARM_REG_PC

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'engineering_a'))
from provision import Assignment, uid

sys.path.insert(0, str(Path(__file__).resolve().parents[3]))
from firmware.payload.protocol import Packet, fragments
from firmware.payload import engineering_a as d07
from concurrent.futures import Future
from firmware.eps.bench import BenchEPS, health

# STM32G0B1 register offsets and masks from the pinned CMSIS device header.
GPIOA, GPIOB = 0x50000000, 0x50000400
CCCR, NBTP, PSR, IR, TXBRP, TXBAR = [0x40006400 + i for i in (0x18, 0x1c, 0x44, 0x50, 0xc8, 0xcc)]
TXBCR, TXBCF = 0x400064d0, 0x400064d8
INIT, MON, DAR = 1, 32, 64
IDLE = 1 << 3
F0, F1, TXBC, TXFQS, TXBTO = [0x40006400 + i for i in (0x90, 0x98, 0xc0, 0xc4, 0xd4)]
RAM, RX0, RX1, TX = [0x4000b400 + i for i in (0, 176, 392, 632)]
TICK = 0x40000024
FLASH, KEYR, SR, CR, OPTR = 0x08000000, 0x40022008, 0x40022010, 0x40022014, 0x40022020
UID, SIZE, RCC_CR = 0x1fff7590, 0x1fff75e0, 0x40021000
ASSIGNMENT, JOURNAL = 0x0807b000, 0x0807c000
NODE, RETURN = 0x20018000, 0x08078000


class Board:
    def __init__(self, image, symbols, identity, record):
        self.symbols = symbols
        self.cpu = Uc(UC_ARCH_ARM, UC_MODE_THUMB | UC_MODE_MCLASS)
        self.trace = []
        for base, size in [(FLASH, 0x80000), (0x20000000, 0x20000), (0x1fff7000, 0x1000),
                           (0x40000000, 0x30000), (GPIOA, 0x1000)]:
            self.cpu.mem_map(base, size)
        self.cpu.mem_map(0xe000e000, 0x1000)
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

    def call(self, symbol, arg1=0, arg2=0, *, live_ms=None, arg0=NODE):
        if symbol == 'ea_poll':
            self.put(TICK, arg1 if live_ms is None else live_ms)
        for reg, value in [(UC_ARM_REG_SP, 0x20020000), (UC_ARM_REG_LR, RETURN | 1),
                           (UC_ARM_REG_R0, arg0), (UC_ARM_REG_R1, arg1), (UC_ARM_REG_R2, arg2)]:
            self.cpu.reg_write(reg, value)
        self.cpu.emu_start(self.symbols[symbol] | 1, RETURN, count=500000)
        assert self.cpu.reg_read(UC_ARM_REG_PC) == RETURN, symbol
        return self.cpu.reg_read(UC_ARM_REG_R0)

    def assert_silent(self):
        assert self.get(GPIOA) >> 24 & 3 == 1
        assert self.get(GPIOA + 0x18) == 1 << 12 and self.get(GPIOB + 0x18) == 2
        assert not self.call('ea_send_probe', 1, 3000)


def check_flash(image, symbols, pair):
    for register in (0x40022018, 0x4002201c):  # ECCR and ECC2R
        for readback in (False, True):
            board = Board(image, symbols, pair.a, pair.record('A'))

            def correct(cpu, access, address, size, value, user):
                if not readback or board.get(JOURNAL + 40) != 0xffffffff:
                    board.put(register, 1 << 30)

            start = JOURNAL + 40 if readback else ASSIGNMENT
            board.cpu.hook_add(UC_HOOK_MEM_READ, correct, begin=start, end=start + 7)
            board.call('ea_board_start')
            assert board.get(register) & (1 << 30)
            assert board.get(JOURNAL + 40) == (0x1000 if readback else 0xffffffff)
            assert not any(event == 'start' for event, _ in board.trace)
            board.assert_silent()

        # Invoke the linked NMI vector, then model reset with only .noinit retained.
        board = Board(image, symbols, pair.a, pair.record('A'))
        board.call('ea_board_start')
        vector = board.get(FLASH + 8)
        assert vector == symbols['NMI_Handler'] | 1
        board.put(register, 1 << 31)
        board.cpu.reg_write(UC_ARM_REG_SP, 0x20020000)
        board.cpu.emu_start(vector, RETURN, count=1000)
        assert board.get(0xe000ed0c) == 0x05fa0004  # SYSRESETREQ
        assert board.get(GPIOA) >> 24 & 3 == 1
        latch = symbols['ea_nmi_latch']
        assert symbols['_ebss'] <= latch < symbols['_heap_start']
        assert board.get(latch) == (0x45414e41 if register == 0x40022018 else 0x45414e42)
        warm = Board(image, symbols, pair.a, pair.record('A'))
        warm.put(latch, board.get(latch))
        reads = []
        warm.cpu.hook_add(UC_HOOK_MEM_READ, lambda *args: reads.append(args[2]),
                          begin=ASSIGNMENT, end=FLASH + 0x7ffff)
        warm.call('ea_board_start')
        warm.assert_silent()
        assert not reads and warm.get(JOURNAL) == 0xffffffff

    # A already saw revision 2 retire it. A second revision 2 must not reinstate it.
    board = Board(image, symbols, pair.a, pair.transfer('A').record('A'))
    board.call('ea_board_start')
    assert board.trace[-1] == ('start', MON)
    restart = Board(image, symbols, pair.a, pair.renew().record('A'))
    restart.cpu.mem_write(JOURNAL, bytes(board.cpu.mem_read(JOURNAL, 0x4000)))
    restart.call('ea_board_start')
    restart.assert_silent()
    assert restart.get(JOURNAL + 48) == 0xffffffff


def check_console(image, symbols, pair):
    # Run the production CAN worker, UART ISR, line parser, driver and HAL.
    # Substitute a successful snapshot queue and step one delay at a time.
    def start(position):
        board = Board(image, symbols, pair.a if position == 'A' else pair.b, pair.record(position))
        cpu = board.cpu
        cpu.reg_write(UC_ARM_REG_SP, 0x2001e000)
        cpu.reg_write(UC_ARM_REG_LR, RETURN | 1)
        cpu.emu_start(symbols['service'] | 1, symbols['xQueueGenericSend'], count=500000)
        assert cpu.reg_read(UC_ARM_REG_PC) == symbols['xQueueGenericSend']
        cpu.reg_write(UC_ARM_REG_R0, 1)  # initial startup snapshot

        def snapshot(cpu, address, size, user):
            cpu.reg_write(UC_ARM_REG_R0, 1)
            cpu.reg_write(UC_ARM_REG_PC, cpu.reg_read(UC_ARM_REG_LR))

        queue = symbols['xQueueGenericSend']
        cpu.hook_add(UC_HOOK_CODE, snapshot, begin=queue, end=queue)
        return board

    def line(board, data, error=0):
        cpu = board.cpu
        context = cpu.context_save()
        for index, byte in enumerate(data):
            board.put(0x4000501c, 32 | (error if index == 5 else 0))  # USART5 ISR
            board.put(0x40005024, byte)  # RDR
            board.call('USART3_4_5_6_LPUART1_IRQHandler')
        cpu.context_restore(context)
        for _ in range(1 + len(data) // 16):
            cpu.emu_start(cpu.reg_read(UC_ARM_REG_LR), symbols['vTaskDelay'], count=50000)
            assert cpu.reg_read(UC_ARM_REG_PC) == symbols['vTaskDelay']

    for node in ('A', 'B'):
        for error, data in [(2, b'probeX eps\n'), (4, b'probeX eps\n'), (8, b'probe eps\n'),
                            (0, b'\n' * 117 + b'probe epsX\n')]:
            board = start(node)
            line(board, data, error)
            if not error:
                line(board, b'\n')  # delimiter lost when the ring was full
            assert not board.get(TXBAR)
            saved = board.cpu.context_save()
            assert board.call('ihu_console_losses') > 0
            board.cpu.context_restore(saved)
            # An intact line is still only an inventory request. Exercise
            # the slot with time advanced and both watchdog peers running.
            board.put(PSR, IDLE)
            board.put(TICK, 750)
            board.put(symbols['idle_progress'], 750)
            board.put(symbols['console_progress'], 750)
            line(board, b'')
            assert not board.get(TXBAR)
            line(board, b'probe eps\n')
            line(board, b'')
            assert board.get(TXBAR) == (1 if node == 'A' else 0)


def check_traffic(image, symbols, pair, snapshot_size):
    def primary(peer=1):
        board = Board(image, symbols, pair.a, pair.record('A'))
        board.call('ea_board_start')
        assert board.get(TXBC) & (1 << 24)  # identifier priority
        assert board.get(RAM) == (2 << 30 | 2 << 27 | 0x691 << 16 | 0x7ff)
        assert board.get(FLASH + 4 * (16 + 21)) == symbols['TIM16_FDCAN_IT0_IRQHandler'] | 1
        assert board.get(0xe000e100) & (1 << 21)
        assert not board.call('ea_send_probe', 4, 0)
        if peer == 4:
            board.call('ea_payload', 1)
        assert board.call('ea_send_probe', peer, 0)
        board.put(PSR, IDLE)
        board.call('ea_poll', 749)
        assert not board.get(TXBAR)
        return board

    for register, value in ((PSR, 0), (PSR, 16), (PSR, 24), (F0, 1), (F1, 1), (TXFQS, 1 << 21)):
        board = primary()
        board.put(register, value)
        board.call('ea_poll', 750)
        assert not board.get(TXBAR)
        board.put(register, IDLE if register == PSR else 0)
        board.call('ea_poll', 751)
        assert board.get(TXBAR) == 1 and board.get(TX) >> 18 == 0x700

    board = primary()
    board.call('ea_poll', 750)
    board.put(TXBRP, 1)
    board.call('ea_poll', 800)
    board.assert_silent()  # pending discovery must not escape the idle slot

    board = primary()
    board.put(PSR, 16)
    board.call('ea_poll', 750)
    board.put(PSR, IDLE)
    board.call('ea_poll', 800)
    board.call('ea_poll', 1750)
    assert not board.get(TXBAR)  # missed slot never becomes a retry

    def incoming(board, fifo, address, can_id, data, now):
        board.put(TICK, now)
        board.put(fifo, 1)
        board.put(address, can_id << 18)
        board.put(address + 4, len(data) << 16)
        board.cpu.mem_write(address + 8, data)

        def ack(*args):
            board.put(fifo, 0)

        hook = board.cpu.hook_add(UC_HOOK_MEM_WRITE, ack, begin=fifo + 4, end=fifo + 4)
        board.call('TIM16_FDCAN_IT0_IRQHandler')
        board.cpu.hook_del(hook)
        assert not board.get(fifo)

    for success in (False, True):
        board = primary()
        incoming(board, F1, RX1, 0x691, bytes(8), 750)
        board.call('ea_poll', 750)
        assert not board.get(TXBAR)  # recently drained RX activity
        board.call('ea_poll', 752)
        assert board.get(TXBAR) == 1
        reply = bytes(board.cpu.mem_read(TX + 8, 4)) + bytes.fromhex('00001234')
        board.put(TXBTO, int(success))
        incoming(board, F0, RX0, 0x701, reply, 753)
        board.call('ea_poll', 753)
        board.put(TXBAR, 0)
        board.call('ea_poll', 1000)
        assert board.get(TXBAR) == int(success)
        if success:
            assert board.get(TX) >> 18 == 0x6a0
            assert board.get(TX + 8) & 0xff == 0x11
            board.put(TXBRP, 1)
            board.call('ea_poll', 1250)
            board.assert_silent()
    # Cross the application's 799/800 ms boundary between reading the
    # worker timestamp and trying to submit the probe.
    board = primary()
    board.call('ea_poll', 799, live_ms=800)
    assert not board.get(TXBAR)

    def report(board):
        # ea_report has six 52-byte d12_stats, then six elements each
        # for session, latest request and timestamp. EPS is route 1.
        address = 0x20019000
        board.call('ea_snapshot', arg0=address)
        raw = struct.unpack('<100I', board.cpu.mem_read(address, 400))
        return dict(sent=raw[13], missed=raw[21], complete=raw[24], boot=raw[79],
                    sample=raw[85], stamp=raw[91], fresh=bool(board.cpu.mem_read(address + 402, 1)[0]))

    def request(board, at, kind, count, route=0x6a0):
        frames = []
        for t in range(at, at + 3 * count):
            board.put(TXBAR, 0)
            board.call('ea_poll', t)
            if board.get(TXBAR):
                assert board.get(TX) >> 18 == route
                size = board.get(TX + 4) >> 16 & 15
                frames.append(bytes(board.cpu.mem_read(TX + 8, size)))
        assert len(frames) == count
        packet = Packet.decode(b''.join(f[4:] for f in frames))
        assert packet.kind == kind and packet.sender == packet.origin == 0x1000
        return packet

    def handshake(board, at, boot, historical=0):
        board.call('ea_poll', at)
        assert board.get(TXBAR) and board.get(TX) >> 18 == 0x700
        board.put(TXBTO, 1)
        reply = bytes(board.cpu.mem_read(TX + 8, 4)) + boot.to_bytes(4, 'big')
        incoming(board, F0, RX0, 0x701, reply, at + 1)
        board.call('ea_poll', at + 1)
        packet = request(board, at + 250, 1, 6)
        for i, f in enumerate(fragments(Packet(2, boot, packet.origin, packet.request))):
            t = at + 270 + 2 * i
            incoming(board, F0, RX0, 0x6a1, f, t)
            board.call('ea_poll', t)
        assert report(board)['boot'] == boot and not report(board)['fresh']

        packet = request(board, at + 1250, 0x18, 6)
        assert not packet.payload
        identity = struct.pack('>BBBB20sII', 1, 2, 3, 0, bytes(range(20)), boot, 100)
        for i, f in enumerate(fragments(Packet(0x19, boot, packet.origin, packet.request, identity))):
            t = at + 1270 + 2 * i
            incoming(board, F0, RX0, 0x6a1, f, t)
            board.call('ea_poll', t)
        assert not report(board)['fresh'] and report(board)['sample'] == historical

    # Drive the linked HAL from the offline peer using the actual transmit
    # elements. No manually injected discovery, identity or health bodies.
    board, peer = primary(), BenchEPS()
    pending = {}
    outgoing = []
    board.put(TXBTO, 1)
    for start, length in ((750, 4), (1000, 40), (2000, 65), (3000, 100)):
        for t in range(start, start + length):
            if t in pending:
                route, data = pending.pop(t)
                incoming(board, F0, RX0, route, data, t)
            board.put(TXBAR, 0)
            board.call('ea_poll', t)
            if board.get(TXBAR):
                route = board.get(TX) >> 18
                size = board.get(TX + 4) >> 16 & 15
                data = bytes(board.cpu.mem_read(TX + 8, size))
                outgoing.append((route, data))
                for arrival, reply_id, frame in peer.feed(route, data, t):
                    assert arrival not in pending
                    pending[arrival] = reply_id, frame
        assert not pending
        assert report(board)['fresh'] == (start == 3000)
    assert [i for i, _ in outgoing] == [0x700] + [0x6a0] * 19
    assert report(board)['sample'] == 3 and report(board)['complete'] == 3
    # ea_report.eps follows the existing 407-byte snapshot, word aligned.
    dest = 0x20019800
    assert board.call('d08_convert', dest, arg0=0x20019000 + 408)
    assert struct.unpack('<6i', board.cpu.mem_read(dest, 24)) == (
        9894, 7769, 7696, 44424, -44424, 25850)
    print('PASS D08 linked HAL discovery, identity, 7 + 30 frames and Rev B conversion')

    def serial(board):
        # Exercise the real publisher and formatter. Substitute queue transport,
        # stack watermark and UART writes at the function boundaries.
        saved, lines, hooks = [], [], []

        def hook(cpu, address, size, user):
            a, b = cpu.reg_read(UC_ARM_REG_R0), cpu.reg_read(UC_ARM_REG_R1)
            if address == symbols['xQueueGenericSend']:
                saved.append(bytes(cpu.mem_read(b, snapshot_size)))
            elif address == symbols['xQueueReceive']:
                if not saved:
                    cpu.reg_write(UC_ARM_REG_PC, RETURN | 1)
                    return
                cpu.mem_write(b, saved.pop())
            elif address == symbols['output']:
                lines.append(bytes(cpu.mem_read(a, b)).decode())
            cpu.reg_write(UC_ARM_REG_R0, 1)
            cpu.reg_write(UC_ARM_REG_PC, cpu.reg_read(UC_ARM_REG_LR))

        for name in ('xQueueGenericSend', 'xQueueReceive', 'uxTaskGetStackHighWaterMark', 'output'):
            addr = symbols[name]
            hooks.append(board.cpu.hook_add(UC_HOOK_CODE, hook, begin=addr, end=addr))
        board.call('publish')
        board.call('diagnostics')
        for h in hooks:
            board.cpu.hook_del(h)
        return ''.join(lines)

    # Force a queued health transaction to carry the forbidden A2 type.
    # Use the actual first A2 fragment at the driver boundary and compare
    # with a valid A0 control under the same idle-controller conditions.
    assert 'd08_request' not in symbols and 'd08_complete' not in symbols
    assert 'switch=inhibited physical=read_only' in serial(board)
    for switch in (True, False):
        test = primary()
        handshake(test, 750, 42)
        test.put(TXFQS, 1 << 21)  # prepare but do not submit
        test.put(TXBAR, 0)
        test.call('ea_poll', 3000)
        assert not test.get(TXBAR)
        test.put(TXFQS, 0)
        query = Packet(0xa0, 4096, 4096, 3, bytes.fromhex('0000002a'))
        # d12_transaction.wire[150] is followed by length, index, type.
        owner = symbols['traffic']
        memory = bytes(test.cpu.mem_read(owner, 2048))
        assert memory.count(query.encode()) == 1
        field = owner + memory.index(query.encode()) + 152
        assert test.cpu.mem_read(field, 1)[0] == query.kind
        if switch:
            query = Packet(0xa2, 4096, 4096, 3, bytes.fromhex('81010000002a0002'))
            test.cpu.mem_write(field, bytes([query.kind]))
        frame = next(fragments(query))
        address = 0x20019800
        test.cpu.mem_write(address, struct.pack('<HB8s', 0x6a0, len(frame), frame))
        assert bool(test.call('submit', 1, address)) == (not switch)
        assert bool(test.get(TXBAR)) == (not switch)
    print('PASS D08 linked driver accepts A0, blocks A2 and excludes simulated switching')

    def observe(board, at, body):
        p = request(board, at, 0xa0, 7)
        for i, f in enumerate(fragments(Packet(0xa1, 42, p.origin, p.request, body))):
            t = at + 30 + 2 * i
            incoming(board, F0, RX0, 0x6a1, f, t)
            board.call('ea_poll', t)
        return serial(board)

    board = primary()
    handshake(board, 750, 42)
    out = observe(board, 3000, health(1, 3012, levels=0xe7))
    assert 'PD3_released=0' in out and 'bms_fault=0' in out and 'U7=unqualified' in out
    assert 'discharge_allowed=' not in out and 'U6=valid' in out and 'PB15_cmd=0' in out
    out = observe(board, 4000, health(2, 4012, pack_sequence=3, pack_age_ms=1012))
    assert 'U7=unqualified' in out and 'pack_mv=' not in out
    out = observe(board, 5000, health(3, 5012))
    assert 'U7=valid' in out and 'discharge_allowed=1' in out
    out = observe(board, 6000, health(4, 6012, pack_sequence=5, pack_age_ms=1012,
                                      safety_status=256, pf_status=32, pack_mv=7100, raw_ibat=1000))
    assert 'U7_conflicts=1 last_seq=5' in out and 'safety=00000100 pf=00000020' in out
    assert 'U6_conflicts=1 last_seq=1' in out and 'U6=unqualified' in out
    assert 'U7=unqualified' in out and 'pack_mv=' not in out and 'ibat_ua=' not in out
    out = observe(board, 7000, health(5, 7012, charger_sequence=0, raw_limit_alerts=0x8000))
    assert 'U6=unqualified seq=1' in out and 'alerts=' not in out
    out = observe(board, 8000, health(6, 8012, raw_limit_alerts=0x4000, charger_read_ms=20))
    assert 'read_ms=108 pec=1' in out and 'alerts=4000,' in out and 'ibat_ua=' not in out
    for at in (9000, 10000, 11000):
        request(board, at, 0xa0, 7)
        board.call('ea_poll', at + 250)
        if at == 9000:
            out = serial(board)
            assert 'health=historical' in out and 'ibat_ua=' not in out
    assert not report(board)['boot']
    base = 32770000
    board.call('ea_poll', base)
    assert board.call('ea_send_probe', 1, base + 10)
    handshake(board, base + 750, 42, historical=8)
    out = observe(board, base + 3000, health(32774, base + 3012))
    assert 'health=historical' in out and 'pack_mv=' not in out
    out = observe(board, base + 4000, health(32775, base + 4012))
    assert 'D08 live=1' in out and 'U7=valid' in out and 'U6=unqualified' in out
    out = observe(board, base + 5000, health(32776, base + 5012))
    assert 'U6=valid' in out and 'ibat_ua=-44424' in out
    print('PASS D08 linked UART isolation, conflicting data, status age and same-boot recovery')

    # Exercise the linked allowlist, identity binding and UART.
    board = primary(2)
    board.call('ea_poll', 750)
    assert board.get(TX) >> 18 == 0x700
    board.put(TXBTO, 1)
    header = bytes(board.cpu.mem_read(TX + 8, 4))
    assert header[:2] == bytes([1, 2])
    incoming(board, F0, RX0, 0x702, header + (42).to_bytes(4, 'big'), 751)
    board.call('ea_poll', 751)
    identity = struct.pack('>BBBB20sII', 0, 41, 0, 0, bytes(range(20)), 42, 2000)
    rx = bytes.fromhex('011801fffd00020300001000000000070000000800000009000000f086000063')
    for at, kind, data in [(1250, 1, b''), (2250, 0x18, identity), (3250, 0xa8, rx)]:
        query = request(board, at, kind, 7 if kind == 0xa8 else 6, 0x710)
        assert query.payload == ((42).to_bytes(4, 'big') if kind == 0xa8 else b'')
        for i, f in enumerate(fragments(Packet(kind + 1, 42, query.origin, query.request, data))):
            t = at + 30 + 2 * i
            incoming(board, F0, RX0, 0x711, f, t)
            board.call('ea_poll', t)
    out = serial(board)
    assert 'D09 radio boot=42 fw=0.41.0' in out and 'Y24=receive_only' in out
    assert 'tx_inhibited=1' in out and 'windows=99 decoded=7 rejected=8 dropped=9' in out
    assert 'D08 EPS_REV_B identity=unavailable' in out
    request(board, 4250, 0xa8, 7, 0x710)
    board.call('ea_poll', 4500)
    out = serial(board)
    assert 'D09 live=0 health=historical' in out and 'Y24=receive_only' not in out
    query = request(board, 5250, 0xa8, 7, 0x710)
    fault = bytearray(rx)
    fault[2:5] = bytes([3, 0xf7, 0])  # unverified, clock check cleared, reg3 unknown
    fault[29] = 2  # first fault was the clock
    for i, f in enumerate(fragments(Packet(0xa9, 42, query.origin, query.request, bytes(fault)))):
        t = 5280 + 2 * i
        incoming(board, F0, RX0, 0x711, f, t)
        board.call('ea_poll', t)
    out = serial(board)
    assert 'Y24=mute_unverified fault=2 tx_inhibited=1' in out and 'Y24=receive_only' not in out
    print('PASS D09 linked radio identity, RX-only health, failed poll and unverified mute on UART')

    class Work:
        closed = False
        drain = Future()

        def sample(self, now):
            return d07.Sample(321, 450, flags=d07.WORKER | d07.STORAGE | d07.WRITES)

        def close(self):
            self.closed = True

        def finish(self):
            assert self.closed
            return self.drain

    # End-to-end against the Python peer, including FIFO1 and the board allowlist.
    for live in (False, True):
        board = primary(4)
        work = Work()
        work.drain = Future()
        calls = []
        jetson = d07.Peer(dict(git='ab'*20, dirty=0, version='0.8.0'),
                          0x8000002a if live else 42, 1, 'A', 0, work,
                          poweroff=(lambda: calls.append('mock')) if live else None,
                          verified_7w=True, final_ms=15000)
        board.put(TXBTO, 1)
        pending = None
        stop_sent = 0
        assert not board.call('ea_stop', int(live), 749)

        def drive(start, length):
            nonlocal pending, stop_sent
            for t in range(start, start + length):
                if pending:
                    route, data = pending
                    jetson.confirm(route, data, t)
                    fifo, addr = (F1, RX1) if route == 0x691 else (F0, RX0)
                    incoming(board, fifo, addr, route, data, t)
                board.put(TXBAR, 0)
                board.call('ea_poll', t)
                if board.get(TXBAR):
                    route = board.get(TX) >> 18
                    assert route in (0x700, 0x740, 0x690)
                    stop_sent += int(route == 0x690)
                    size = board.get(TX + 4) >> 16 & 15
                    jetson.feed(route, bytes(board.cpu.mem_read(TX + 8, size)), t)
                pending = jetson.tick(t)
            assert not pending

        for at in (750, 1500, 2500, 3500):
            drive(at, 90)
        out = serial(board)
        assert 'D07 live=1 layout=2' in out and 'free_MiB=321' in out and 'temp_dC=450' in out
        assert not board.call('ea_stop', int(not live), 3600)
        if live and 'live_build=0' in out:
            assert not board.call('ea_stop', 1, 3600)
            assert not work.closed and not calls
            continue
        assert board.call('ea_stop', int(live), 3600)
        drive(3600, 75)
        assert stop_sent == 7 and work.closed and 'stop=accepted' in serial(board)
        assert not calls and not board.call('ea_stop', int(live), 3675)
        work.drain.set_result(None)
        drive(3675, 40)
        out = serial(board)
        assert 'stop=saved_reported' in out and 'shutdown=unconfirmed cut=disabled' in out
        assert calls == (['mock'] if live else [])
        assert not board.call('ea_recover')
        board.call('ea_payload', 0)
        assert board.call('ea_recover') and not board.call('ea_stop', int(live), 3720)
    print('PASS D07 linked IHU and Jetson, health, mode gate, FIFO1 STOP, drain and manual recovery')

    for arrival, sampled in [(3249, 3249), (3250, 3250), (3250, 3249)]:
        board = primary()
        handshake(board, 750, 42)
        p = request(board, 3000, 0xa0, 7)
        assert p.payload == (42).to_bytes(4, 'big')
        frames = list(fragments(Packet(0xa1, 42, p.origin, p.request, health(1, 3000))))
        assert len(frames) == 30
        for i, f in enumerate(frames[:-1]):
            t = 3191 + 2 * i
            incoming(board, F0, RX0, 0x6a1, f, t)
            board.call('ea_poll', t)
        incoming(board, F0, RX0, 0x6a1, frames[-1], arrival)
        board.call('ea_poll', sampled, live_ms=arrival)
        stats = report(board)
        assert stats['fresh'] == (arrival < 3250)
        assert stats['stamp'] == (3249 if arrival < 3250 else 0)
        assert stats['missed'] == (arrival >= 3250)
        if arrival < 3250:
            # A changed boot cannot authorize itself. Its matching error
            # does not refresh the old report or keep the old session live.
            p = request(board, 4000, 0xa0, 7)
            for i, f in enumerate(fragments(Packet(0x7f, 43, p.origin, p.request, bytes([3])))):
                t = 4030 + 2 * i
                incoming(board, F0, RX0, 0x6a1, f, t)
                board.call('ea_poll', t)
            board.call('ea_poll', 4250)
            stats = report(board)
            assert stats['stamp'] == 3249 and not stats['fresh'] and not stats['boot']
            board.put(TXBAR, 0)
            board.call('ea_poll', 5000)
            assert not board.get(TXBAR)
            assert board.call('ea_send_probe', 1, 5010)
            handshake(board, 5750, 43)

    for result in ('cancelled', 'late', 'wedged', 'unverified'):
        board = primary()
        handshake(board, 750, 42)
        board.call('ea_poll', 3000)
        board.put(TXBRP, 1)
        board.put(TXBTO, 0)
        board.put(TXBAR, 0)
        board.call('ea_poll', 3049)
        assert not board.get(TXBCR)
        board.call('ea_poll', 3050)
        assert board.get(TXBCR) == 1 and not board.get(TXBAR)
        if result != 'wedged':
            board.put(TXBRP, 0)
            board.put(TXBCF, int(result == 'cancelled'))
            board.put(TXBTO, int(result == 'late'))
        board.call('ea_poll', 3052 if result == 'wedged' else 3051)
        if result in ('wedged', 'unverified'):
            board.assert_silent()
        else:
            stats = report(board)
            assert stats['missed'] == 1 and stats['sent'] == 12 + (result == 'late')
            assert not board.get(TXBAR)
            # Model successful completions for the next, independent poll.
            board.put(TXBCF, 0)
            board.put(TXBTO, 1)
            p = request(board, 4000, 0xa0, 7)
            assert p.request == 4  # no replay of request 3
    print('PASS live TIM2 deadlines, session suspension, re-probe and verified TX cancellation')
    print('PASS D12 idle admission, STOP filter, IRQ, discovery completion and EPS deadline')


def check(directory):
    elf = directory / 'ihu-engineering-a.elf'
    lines = subprocess.check_output(['arm-none-eabi-nm', '-S', elf], text=True).splitlines()
    symbols = {parts[-1]: int(parts[0], 16) for parts in map(str.split, lines) if len(parts) >= 3}
    snapshot_size = next(int(line.split()[1], 16) for line in lines if line.endswith(' snapshot_data'))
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
            assert board.cpu.mem_read(JOURNAL, 40) == config.record(node)
            assert board.get(JOURNAL + 40) == (config.revision << 12) | ((config.primary == 'B') << 11)
            assert board.get(CR) & (1 << 31)
            assert board.get(NBTP) == 0x02010c01 and board.get(CCCR) & DAR
            if config.primary == node:
                assert board.trace[-2:] == [('start', 0), ('PA12', 2)]
                assert ('PA12', 2) not in board.trace[:-1]
                assert board.call('ea_send_probe', 1, 0)
                board.put(PSR, IDLE)
                board.call('ea_poll', 750)
                assert board.trace[-1] == ('send', 1)
                board.put(PSR, 0x80)  # bus-off
            else:
                assert board.trace[-1] == ('start', MON) and ('PA12', 2) not in board.trace
                board.assert_silent()
                board.put(CCCR, board.get(CCCR) & ~MON)  # lost monitoring mode
            board.call('ea_poll', 100)
            board.assert_silent()
            board.put(PSR, 0)
            board.assert_silent()
    for register, value in ((NBTP, 0), (IR, 4), (IR, 32), (TXBRP, 1), (RCC_CR, 0)):
        board = Board(image, symbols, pair.a, pair.record('A'))
        board.call('ea_board_start')
        board.put(register, value)
        board.call('ea_poll', 1000)
        board.assert_silent()
    check_flash(image, symbols, pair)
    check_console(image, symbols, pair)
    check_traffic(image, symbols, pair, snapshot_size)
    print('PASS flash banks, NMI lockout, role history and damaged UART lines')
    print('PASS Engineering A ARM startup, pin ordering, role transfer and fault inhibition')


if __name__ == '__main__':
    check(Path(sys.argv[1]))
