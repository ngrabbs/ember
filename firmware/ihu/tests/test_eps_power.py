"""Offline D08 lifecycle using the C scheduler, two Python peers and a fake clock."""
from concurrent.futures import Future
import ctypes
from pathlib import Path
import struct
import subprocess
import sys
import tempfile
import unittest

TESTS = Path(__file__).resolve().parent
EA = TESTS.parent / 'engineering_a'
sys.path.insert(0, str(TESTS.parents[2]))
from firmware.eps.bench import BenchEPS
from firmware.eps.switch_sim import GuardedEPS, COMMAND, RESULT, SWITCH
from firmware.payload import engineering_a as d07
from firmware.payload.protocol import Packet, fragments
from ground.ember.codec import DICTIONARY

EMPTY, RUNNING, ACCEPTED, REPORTED, REJECTED, UNKNOWN = range(6)
WHY = SWITCH['reasons']


class Work:
    def __init__(self):
        self.drain = Future()
        self.closed = False

    def sample(self, now):
        return d07.Sample(321, 450, flags=d07.WORKER | d07.STORAGE | d07.WRITES)

    def close(self):
        self.closed = True

    def finish(self):
        assert self.closed
        return self.drain


def fixture(revision, primary):
    eps = GuardedEPS(42, revision, 'AB'[primary-1])
    eps.local_clear(reviewed=True)
    eps.mode = 'external'
    # Only the synthetic test vector fits. These are raw simulator inputs.
    eps.limits = {key: (value-1, value+1) for key, value in dict(
        pack_mv=7700, group1_mv=3840, group2_mv=3860, net_ma=-321, ts1_dC=242, ts2_dC=253,
        raw_vbat=20000, raw_vin=6000, raw_vout=4700, raw_ibat=-1000, raw_iin=1000,
        raw_die_temp=13500).items()}
    return eps


class PowerTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        temp = tempfile.TemporaryDirectory()
        cls.addClassCleanup(temp.cleanup)
        out = Path(temp.name)
        cc = ['cc', '-std=c11', '-Wall', '-Wextra', '-Werror', '-DIHU_ENGINEERING_A',
              '-DD08_POWER_SIM', '-I' + str(EA), '-I' + str(TESTS.parents[1] / 'comms_transport'),
              EA/'authority.c', EA/'eps_health.c', EA/'eps_power.c', EA/'traffic.c',
              TESTS/'engineering_a_power.c']
        subprocess.run([*cc, '-DCHECK_GATES', '-o', out/'gates'], check=True)
        subprocess.run([out/'gates'], check=True, timeout=5)
        subprocess.run([*cc, '-shared', '-fPIC', '-o', out/'sim.so'], check=True)
        cls.ihu = ctypes.CDLL(str(out/'sim.so'))
        for name in ('start', 'receive', 'ready', 'monitor', 'fault', 'delay'):
            getattr(cls.ihu, 'sim_' + name).restype = None

    def setUp(self):
        self.reset()

    def reset(self, revision=1, primary=1):
        self.ihu.sim_start(revision, primary)
        self.now = 0
        self.out = ctypes.create_string_buffer(8)
        self.eps = fixture(revision, primary)
        self.payload = self.pending = None
        self.stream = {}
        self.trace = []
        self.drop = False
        self.assertTrue(self.ihu.sim_probe(1, 0))

    def until(self, end):
        while self.now < end:
            t = self.now
            if self.pending:
                route, data = self.pending
                self.payload.confirm(route, data, t)
                self.ihu.sim_receive(route, data, len(data), t)
            if t in self.stream:
                route, data = self.stream.pop(t)
                self.ihu.sim_receive(route, data, len(data), t)
            frame = self.ihu.sim_tick(t, self.out)
            self.assertGreaterEqual(frame, 0)
            if frame:
                route, data = frame >> 8, self.out.raw[:frame & 255]
                self.trace.append((t, route, data))
                if self.payload:
                    self.payload.feed(route, data, t)
                for at, reply, part in self.eps.feed(route, data, t):
                    if not self.drop:
                        self.stream[at] = reply, part
            self.pending = self.payload.tick(t) if self.payload else None
            self.now += 1

    def command(self, target, expected='OK', mode=1):
        result = self.ihu.sim_command(target, self.now, mode)
        self.assertEqual(result, WHY[expected], (self.now, target, expected, result))
        if not result:
            self.eps.supervise(self.ihu.sim_request(), target, self.now)

    def power_up(self):
        self.command(1)
        self.until(self.now + 35)
        self.assertEqual((self.ihu.sim_state(), self.eps.commanded), (REPORTED, 1))
        self.assertTrue(self.ihu.sim_record())

    def start_payload(self, boot):
        self.work = Work()
        self.payload = d07.Peer(dict(git='ab'*20, dirty=0, version='0.8.0'),
                                boot, 1, 'A', self.now, self.work, verified_7w=True)
        self.ihu.sim_ready(1)
        self.assertTrue(self.ihu.sim_probe(4, self.now))
        self.until(self.now + 3500)
        self.assertTrue(self.ihu.sim_stop(self.now))
        self.until(self.now + 60)
        self.assertTrue(self.work.closed)
        self.assertEqual(self.ihu.sim_stop_state(), ACCEPTED)

    def saved(self):
        self.work.drain.set_result(None)
        self.until(self.now + 40)
        self.assertEqual(self.ihu.sim_stop_state(), REPORTED)
        stamp = self.ihu.sim_saved_at()
        self.eps.observe_saved(self.eps.cycle, self.ihu.sim_stop_id(), stamp)
        return stamp

    def test_build_guards(self):
        for options in (['-DIHU_STM32'], ['-DD07_LIVE_STOP=1', '-DD07_FINAL_MS=1000']):
            result = subprocess.run(['cc', '-std=c11', '-DD08_POWER_SIM', *options,
                                     '-I' + str(TESTS.parents[1] / 'comms_transport'),
                                     '-fsyntax-only', EA / 'traffic.c'], capture_output=True, text=True)
            self.assertNotEqual(result.returncode, 0)
            self.assertIn('D08 simulated switching is restricted', result.stderr)

    def test_command_wins_free_poll_slot(self):
        self.until(5000)
        self.power_up()
        frames = [d for t, route, d in self.trace if t >= 5000 and route == 0x6a0]
        self.assertEqual(frames, list(fragments(self.eps.cached[0])))
        self.until(5999)
        self.assertEqual(self.eps.sequence, 2)  # no catch-up poll
        self.until(6100)
        self.assertEqual(self.eps.sequence, 3)

    def test_observation_cycles(self):
        self.until(3100)
        self.command(1, 'SESSION')
        self.until(4100)
        for boot in (100, 101):
            self.power_up()
            self.start_payload(boot)
            self.command(0, 'SHUTDOWN')  # A5 alone
            stamp = self.saved()
            self.command(0, 'SHUTDOWN')  # delay unset
            self.ihu.sim_delay(500)
            self.eps.cut_delay_ms = 500
            self.until(stamp + 499)
            self.command(0, 'SHUTDOWN')
            self.until(stamp + 500)
            self.assertEqual(self.eps.commanded, 1)  # elapsed never sends a command
            self.command(0)
            self.until(self.now + 40)
            self.assertEqual((self.ihu.sim_state(), self.eps.commanded), (REPORTED, 0))
            self.assertTrue(self.ihu.sim_record())
            self.ihu.sim_delay(0)
            self.payload = None
            self.ihu.sim_ready(0)
            self.assertTrue(self.ihu.sim_recover())
            self.until(self.now + 1100)
            self.command(0, 'STATE')
        self.assertEqual(self.eps.changes, 4)

    def test_dictionary_and_idempotence(self):
        self.assertFalse(any(m['name'] == 'EPS_REV_B_SWITCH' for m in DICTIONARY['messages']))
        self.assertEqual((SWITCH['node'], SWITCH['request_id'], SWITCH['reply_id'],
                          SWITCH['query_type'], SWITCH['report_type']), (1, 0x6a0, 0x6a1, 162, 163))
        self.until(4100)
        self.power_up()
        cmd, ack = self.eps.cached
        self.assertEqual(cmd.payload.hex(), '81010000002a0002')
        self.assertEqual(ack.payload.hex(), '8101000101000200')
        self.assertEqual(RESULT.unpack(ack.payload), (129, 1, 0, 1, 1, 2, 0))
        frames = [(t, d) for t, route, d in self.trace if t >= 4100 and route == 0x6a0]
        self.assertEqual(frames, list(zip(range(4100, 4116, 2), fragments(cmd))))
        self.assertEqual(len(list(fragments(ack))), 8)
        self.until(5150)
        self.eps.interrupt()
        self.assertEqual(self.exchange(cmd), ack)  # cached command, newer poll, now low
        self.assertEqual(self.eps.changes, 1)
        self.assertFalse(self.eps.commanded)
        self.assertIsNone(self.exchange(Packet(162, 4096, 4096, cmd.request,
                                               COMMAND.pack(129, 0, 42, 2)), 5400))

    def exchange(self, packet, at=5200, peer=None):
        frames = []
        for i, part in enumerate(fragments(packet)):
            frames.extend((peer or self.eps).feed(0x6a0, part, at + 2*i))
        if frames:
            return Packet.decode(b''.join(data[4:] for _, _, data in frames))

    def test_lost_reply_requires_reconciliation(self):
        self.until(4100)
        self.drop = True
        self.command(1)
        self.until(4350)
        self.assertEqual(self.ihu.sim_state(), RUNNING)
        self.until(4351)
        self.assertEqual((self.ihu.sim_state(), self.eps.commanded), (UNKNOWN, 1))
        self.assertFalse(self.ihu.sim_record())
        self.command(1, 'UNCERTAIN')
        self.drop = False
        for i, part in enumerate(fragments(self.eps.cached[1])):
            self.stream[4400 + i*2] = 0x6a1, part
        self.assertTrue(self.ihu.sim_probe(1, self.now))
        self.until(7100)
        self.assertFalse(self.ihu.sim_record())
        self.until(9100)
        self.assertTrue(self.ihu.sim_record())
        self.command(1, 'STATE')
        self.command(0, 'SHUTDOWN')
        self.assertEqual(self.eps.changes, 1)
        self.eps.interrupt()
        self.until(11100)
        self.command(1)
        self.until(11140)
        self.assertEqual(self.ihu.sim_reason(), WHY['FAULT'])
        self.assertFalse(self.eps.commanded)
        self.eps.local_clear(reviewed=True)
        self.assertTrue(self.ihu.sim_record())
        self.until(12100)
        self.assertFalse(self.eps.commanded)
        self.power_up()

    def test_inputs_expiry_and_battery_exception(self):
        self.eps.mode = 'battery_idle'
        self.until(4100)
        self.command(1, 'CHARGER')
        self.command(1, 'CHARGER', mode=0)
        self.command(1, mode=2)
        self.until(4150)
        self.assertEqual(self.eps.commanded, 1)
        self.drop = True
        self.until(8500)
        self.assertEqual(self.eps.commanded, 1)
        self.assertTrue(self.ihu.sim_record())
        self.command(0, 'SESSION')

    def test_required_inputs(self):
        for key, value, reason in (
                ('levels', 0xf6, 'FAULT'), ('levels', 0xf5, 'FAULT'), ('levels', 0xf3, 'FAULT'),
                ('levels', 0xe7, 'PACK'), ('levels', 0xb7, 'PACK'), ('levels', 0x77, 'PACK'),
                ('pack_age_ms', 2999, 'PACK'), ('pack_quality', 4, 'PACK'),
                ('discharge_allowed', 0, 'PACK'), ('operation_status', 1, 'PACK'),
                ('safety_status', 1, 'PACK'), ('pf_status', 1, 'PACK'), ('battery_status', 1, 'PACK'),
                ('levels', 0xd7, 'CHARGER'), ('charger_age_ms', 6500, 'CHARGER'),
                ('charger_quality', 4, 'CHARGER'), ('raw_charge_status', 1, 'CHARGER'),
                ('raw_config_bits', 1, 'CHARGER'), ('raw_chem_cells', 0, 'CHARGER'),
                ('pack_mv', 0, 'LIMITS'), ('group1_mv', 0, 'LIMITS'), ('group2_mv', 0, 'LIMITS'),
                ('net_ma', 0, 'LIMITS'), ('ts1_dC', 0, 'LIMITS'), ('ts2_dC', 0, 'LIMITS'),
                ('raw_vin', 0, 'LIMITS'), ('raw_ibat', 0, 'LIMITS')):
            with self.subTest(key=key, value=value):
                self.reset()
                self.eps.inputs[key] = value
                self.until(4100)
                self.command(1, reason)
                self.assertEqual(self.ihu.sim_state(), EMPTY)
                self.assertFalse(self.eps.commanded)

    def test_local_recheck_and_busy(self):
        self.until(4001)
        self.command(1, 'BUSY')
        self.until(4100)
        self.command(1)
        self.until(4110)
        self.eps.inputs['group2_mv'] = 0
        self.until(4150)
        self.assertEqual((self.ihu.sim_state(), self.ihu.sim_reason()), (REJECTED, WHY['LIMITS']))
        self.assertFalse(self.eps.commanded)
        self.command(1, 'BUSY')  # retain before recording
        self.eps.inputs.clear()
        self.until(5200)
        self.assertFalse(self.eps.commanded)
        self.assertTrue(self.ihu.sim_record())

    def test_invalidation(self):
        for cause in ('monitor', 'fault', 'overflow', 'reset'):
            with self.subTest(cause=cause):
                self.reset()
                self.until(4100)
                self.command(1)
                self.until(4107)
                if cause == 'overflow':
                    for _ in range(49):
                        self.ihu.sim_receive(0x6a1, b'12345678', 8, self.now)
                    self.assertEqual(self.ihu.sim_tick(self.now, self.out), -1)
                elif cause == 'reset':
                    self.ihu.sim_start(1, 1)
                else:
                    getattr(self.ihu, 'sim_' + cause)()
                if cause != 'overflow':
                    self.until(4160)
                self.assertFalse(self.eps.commanded)
                self.assertNotEqual(self.ihu.sim_state(), REPORTED)

    def test_session_loss_after_saved(self):
        self.until(4100)
        self.power_up()
        self.start_payload(100)
        self.saved()
        self.ihu.sim_delay(500)
        self.drop = True
        self.until(8400)
        self.drop = False
        self.until(10200)
        self.command(0, 'SHUTDOWN')
        self.assertEqual(self.eps.commanded, 1)

    def test_peer_guards(self):
        self.until(4100)
        for sender in (0x1800, 0x2000, 0x17ff):
            self.assertFalse(self.eps.feed(0x700, struct.pack('>BBHI', 1, 1, 2, sender), 4100))
        self.assertEqual(self.eps.origin, 4096)
        for target, layout, boot in ((2, 129, 42), (1, 1, 42), (1, 129, 43)):
            body = COMMAND.pack(layout, target, boot, 2)
            self.assertIsNone(self.exchange(Packet(162, 4096, 4096, 5, body), 4110))
        body = COMMAND.pack(129, 1, 42, 2)
        self.assertEqual(self.exchange(Packet(162, 4096, 4096, 5, body), 4200).payload[2], WHY['OPERATOR'])
        self.assertFalse(self.eps.commanded)
        self.assertFalse(self.eps.feed(0x700, bytes.fromhex('0101000100001000'), 4300))
        self.assertTrue(self.eps.feed(0x700, bytes.fromhex('0101000200001001'), 4301))
        self.assertIsNone(self.exchange(Packet(162, 4096, 4096, 6, body), 4400))
        self.assertFalse(self.eps.commanded)
        self.assertFalse(self.eps.cleared)
        # The existing read-only fixture rejects even well-formed simulator commands.
        peer = BenchEPS()
        peer.feed(0x700, bytes.fromhex('0101000100001000'), 1)
        for number, kind in enumerate((1, 0x18, 0xa2), 1):
            ack = self.exchange(Packet(kind, 4096, 4096, number, body if kind == 162 else b''),
                                number*100, peer)
        self.assertEqual(ack.kind, 0x7f)

    def test_wrong_reply_never_confirms(self):
        for bad in ('boot', 'origin', 'full_id', 'sequence', 'target', 'state', 'reserved', 'link'):
            with self.subTest(bad=bad):
                self.reset()
                self.until(4100)
                self.drop = True
                self.command(1)
                self.until(4120)
                _, reply = self.eps.cached
                p = bytearray(reply.payload)
                if bad in ('sequence', 'target', 'state', 'reserved'):
                    p[dict(sequence=6, target=4, state=3, reserved=7)[bad]] ^= 1
                invalid = Packet(127 if bad == 'link' else 163,
                                 43 if bad == 'boot' else 42,
                                 4097 if bad == 'origin' else 4096,
                                 reply.request + (65536 if bad == 'full_id' else 0),
                                 bytes([6]) if bad == 'link' else bytes(p))
                for i, part in enumerate(fragments(invalid)):
                    self.stream[4120 + i*2] = 0x6a1, part
                self.until(4351)
                self.assertEqual(self.ihu.sim_state(), UNKNOWN)
                self.assertFalse(self.ihu.sim_record())
                self.assertEqual(self.eps.changes, 1)

    def test_reassigned_primary_and_reset(self):
        self.reset(2, 2)
        self.assertFalse(self.eps.feed(0x700, bytes.fromhex('0101000100001000'), 1))
        self.until(4100)
        self.power_up()
        self.assertEqual(self.eps.origin, 0x2800)
        self.ihu.sim_monitor()
        self.until(4150)
        self.command(0, 'AUTHORITY')
        self.assertEqual(self.eps.changes, 1)

    def test_cycle_cannot_reuse_payload_boot(self):
        self.until(4100)
        self.power_up()
        self.start_payload(100)
        stamp = self.saved()
        self.ihu.sim_delay(500)
        self.eps.cut_delay_ms = 500
        self.until(stamp + 500)
        self.command(0)
        self.until(self.now + 35)
        self.assertTrue(self.ihu.sim_record())
        self.payload = None
        self.ihu.sim_ready(0)
        self.assertTrue(self.ihu.sim_recover())
        self.until(self.now + 1100)
        self.power_up()
        self.start_payload(100)
        stamp = self.saved()
        self.until(stamp + 500)
        self.command(0, 'SHUTDOWN')
        self.assertEqual(self.eps.commanded, 1)

    def test_local_clear_and_shutdown_proof(self):
        self.until(4100)
        self.power_up()
        self.until(5150)
        seq = self.eps.sequence
        packet = Packet(162, 4096, 4096, 7, COMMAND.pack(129, 0, 42, seq))
        self.eps.supervise(7, 0, 5200)
        self.assertEqual(self.exchange(packet).payload[2], WHY['SHUTDOWN'])
        self.assertEqual(self.eps.commanded, 1)
        self.eps.interrupt()
        self.eps.local_clear(reviewed=False)
        self.assertFalse(self.eps.cleared)
        self.assertEqual(self.exchange(Packet(0xa7, 4096, 4096, 8), 5400).kind, 0x7f)
        self.assertFalse(self.eps.cleared)
        self.assertFalse(self.eps.commanded)

    def test_local_on_inhibits(self):
        for case, reason in (('stale_seq', 'SESSION'), ('age', 'SESSION'), ('pack', 'PACK'),
                             ('idle', 'CHARGER'), ('unknown', 'CHARGER'), ('late', 'OPERATOR'),
                             ('fault', 'FAULT'), ('unset', 'LIMITS')):
            with self.subTest(case=case):
                self.reset()
                self.until(4100)
                eps = self.eps
                eps.supervise(5, 1, 4100)
                if case == 'fault':
                    eps.inputs['levels'] = 0xf6
                if case == 'pack':
                    eps.inputs['discharge_allowed'] = 0
                if case == 'idle':
                    eps.inputs['raw_telemetry_status'] = 0
                    eps.inputs['charger_quality'] = 0
                if case == 'unknown':
                    eps.mode = None
                if case == 'unset':
                    eps.limits.clear()
                at = {'age': 7100, 'late': 4330}.get(case, 4100)
                seq = 1 if case == 'stale_seq' else 2
                packet = Packet(162, 4096, 4096, 5, COMMAND.pack(129, 1, 42, seq))
                self.assertEqual(self.exchange(packet, at).payload[2], WHY[reason])
                self.assertEqual(eps.changes, 0)

    def test_lost_off_requires_manual_recovery(self):
        self.until(4100)
        self.power_up()
        self.start_payload(100)
        stamp = self.saved()
        self.ihu.sim_delay(500)
        self.eps.cut_delay_ms = 500
        self.until(stamp + 500)
        self.drop = True
        self.command(0)
        self.until(self.now + 251)
        self.assertEqual((self.ihu.sim_state(), self.eps.commanded), (UNKNOWN, 0))
        self.assertFalse(self.ihu.sim_record())
        self.assertFalse(self.ihu.sim_probe(1, self.now))  # D07 still latched
        self.command(1, 'UNCERTAIN')
        self.payload = None
        self.drop = False
        self.ihu.sim_ready(0)
        self.assertTrue(self.ihu.sim_recover())
        self.assertTrue(self.ihu.sim_probe(1, self.now))
        self.until(self.now + 6200)
        self.assertTrue(self.ihu.sim_record())
        self.assertEqual(self.eps.changes, 2)
        self.assertFalse(self.eps.commanded)
