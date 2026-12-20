"""INT-01 through INT-13. One host scheduler, D04 pair and concurrent peers."""
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
import struct
import sys
import tempfile
import threading
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[3]))
from firmware.ihu.tests.qualification.bus import Bus, build, PAIR, EPS, RADIO, PAYLOAD, SAFE
from firmware.ihu.tests.qualification.soak import endurance
from firmware.ihu.tests.test_eps_power import ACCEPTED, REPORTED, UNKNOWN, WHY
from firmware.payload import engineering_a as d07, jetson
from firmware.payload.protocol import Packet, fragments
from firmware.ihu.tests.qualification.trace import analyze


class Integration(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        tmp = tempfile.TemporaryDirectory()
        cls.addClassCleanup(tmp.cleanup)
        cls.a = build(tmp.name)
        cls.g = build(tmp.name, guarded=True)
        cls.b = build(tmp.name, PAIR.transfer('A'), guarded=True)

    def setUp(self):
        self.bus = Bus(self.a)

    def stop(self, at):
        bus = self.bus
        bus.until(at)
        self.assertTrue(bus.c.sim_stop(at))
        bus.until(at + 65)
        self.assertEqual(bus.c.sim_stop_state(), ACCEPTED)
        self.assertTrue(bus.work.closed)
        stats = bus.stats(0)
        start = next(us for us, route, _, _ in bus.trace if route == 0x690)
        self.assertLessEqual(start - 1000*stats['submitted_ms'], 10000)
        self.assertLess(stats['accepted_ms'] - at, 250)

    def test_int01_cold_start(self):
        self.bus.until(2500)
        self.assertEqual(self.bus.trace, [])
        self.assertFalse(hasattr(self.a, 'sim_command'))
        self.assertFalse(hasattr(self.a, 'd08_request'))
        self.assertEqual(self.bus.stats()['state'], SAFE)
        self.assertFalse(self.a.monitor_probe(self.bus.now))
        self.assertFalse(self.a.radio_live())
        self.assertFalse(self.a.sim_stop(self.bus.now))

    def test_int02_discovery(self):
        b = self.bus
        b.start()
        self.assertEqual([t for t, r, _, _ in b.trace if r == 0x700],
                         [750000, 2760000, 4770000])
        self.assertEqual(self.a.monitor_boot_seen(), b.stats()['boot'])
        self.assertFalse(self.a.monitor_probe(b.now))
        for route in (EPS, RADIO, PAYLOAD):
            self.assertTrue(self.a.sim_fresh(route))
        self.assertTrue(b.eps.identified and b.payload.identified and self.a.radio_live())

    def test_int03_normal_schedule(self):
        b = self.bus
        b.start()
        b.until(18000)
        for route, phase in [(0x6a0, 0), (0x710, 250), (0x740, 500)]:
            self.assertEqual([us//1000 for us, r, f, _ in b.trace
                              if us >= 8000000 and r == route and f[0] & 1],
                             list(range(8000+phase, 18000, 1000)))
        self.assertFalse(b.lost)
        self.assertLessEqual(b.stats()['peak_1s'], 185)
        self.assertLessEqual(b.stats()['peak_100ms'], 74)

    def test_int04_observation_cycle(self):
        self.bus = b = Bus(self.g)
        b.start(power=True)
        self.stop(8120)
        b.work.drain.set_result(None)
        b.until(8250)
        self.assertEqual(self.g.sim_stop_state(), REPORTED)
        self.assertEqual(b.payload.stage, 'simulated')
        stamp = self.g.sim_saved_at()
        b.eps.observe_saved(b.eps.cycle, self.g.sim_stop_id(), stamp)
        b.eps.cut_delay_ms = 500  # synthetic only
        self.g.sim_delay(500)
        b.until(stamp + 499)
        self.assertEqual(self.g.sim_command(0, b.now, 1), WHY['SHUTDOWN'])
        b.until(stamp + 500)
        self.assertEqual(b.eps.commanded, 1)
        b.switch(0)
        b.until(8900)
        self.assertEqual((self.g.sim_state(), b.eps.commanded, b.eps.changes), (REPORTED, 0, 2))
        self.assertTrue(self.g.sim_record())
        self.g.sim_ready(0)
        self.assertTrue(self.g.sim_recover())
        self.assertFalse(self.g.sim_stop(b.now))

    def test_int05_stop_during_write_and_eps_reply(self):
        # Hold a local synthetic capture job open across STOP. The production
        # writer and sync_tree operate only on this temporary directory.
        with tempfile.TemporaryDirectory() as tmp, ThreadPoolExecutor(1) as pool:
            work = jetson.Work(Path(tmp), pool)
            release = threading.Event()

            def job():
                if not release.wait(10):
                    raise TimeoutError()
                work.write('observation.bin', b'frame')

            try:
                work.update(7000)
                work.reading.result(timeout=5)
                work.update(7001)
                self.assertTrue(work.admit(job, d07.CAMERAS | d07.CAPTURE | d07.WRITES))
                b = self.bus
                b.start(work=work)
                self.stop(8020)
                self.assertGreater(b.lost['eps'], 0)
                b.until(20000)  # almost 12 s of simulated drain time
                self.assertEqual(self.a.sim_stop_state(), ACCEPTED)
                self.assertTrue(self.a.sim_fresh(EPS) and self.a.sim_fresh(RADIO))
                self.assertFalse(work.admit(job))
                release.set()
                b.payload.drain.result(timeout=5)
                b.until(20100)
                self.assertEqual(self.a.sim_stop_state(), REPORTED)
                self.assertEqual((Path(tmp)/'observation.bin').read_bytes(), b'frame')
            finally:
                release.set()
                work.close()

    def test_int05_stop_interrupts_partial_status(self):
        b = self.bus
        b.start()
        self.stop(8505)
        b.work.drain.set_result(None)
        b.until(8900)
        report = analyze(b.trace, 4096)
        self.assertFalse(report['findings'])
        self.assertEqual(report['completed']['690'], 1)
        self.assertEqual(len(report['interrupted_polls']), 1)
        # Missing without STOP is still an error.
        cut = [row for row in b.trace if row[0] < 8505000]
        self.assertIn('incomplete_packet', analyze(cut, 4096)['findings'])

    def test_int05_stop_during_status_reply(self):
        b = self.bus
        b.start()
        self.stop(8550)
        b.work.drain.set_result(None)
        b.until(8950)
        status_end = max(t for t, r, *_ in b.trace if r == 0x741)
        stop = [t for t, r, *_ in b.trace if r == 0x690]
        self.assertTrue(stop[0] < status_end < stop[-1])
        report = analyze(b.trace, 4096)
        self.assertFalse(report['findings'])
        self.assertEqual(report['completed']['690'], 1)
        # Without the previous valid poll, this reply would be too late.
        no_baseline = [row for row in b.trace
                       if not (7500000 <= row[0] < 7600000 and row[1] in (0x740, 0x741))]
        self.assertIn('invalid_stop', analyze(no_baseline, 4096)['findings'])

    def test_int06_loss_of_primary(self):
        b = self.bus
        b.start()
        b.until(8120)
        b.offline = True
        b.until(39120)
        self.assertFalse(self.a.monitor_probe(b.now))
        self.assertFalse(self.a.radio_live())
        self.assertFalse(any(t >= 8120000 for t, *_ in b.trace))
        old_boot = b.stats()['boot']
        b.boot(primary_only=True)
        self.assertEqual(b.stats()['boot'], old_boot + 1)
        self.assertFalse(self.a.sim_stop(b.now))
        self.assertFalse(self.a.sim_fresh(EPS))

    def test_int07_sensor_and_session_loss(self):
        self.bus = b = Bus(self.g)
        b.eps.inputs['pack_quality'] = 4
        b.probe(1)
        b.until(2760)
        b.probe(2)
        b.until(4150)
        self.assertEqual(self.g.sim_command(1, b.now, 1), WHY['PACK'])
        b.eps.inputs.clear()
        b.until(5150)
        b.switch(1)
        b.until(5300)
        b.drop.add(0x6a1)
        b.until(9450)
        self.assertFalse(self.g.sim_fresh(EPS))
        self.assertTrue(self.g.sim_fresh(RADIO))
        self.assertEqual((b.eps.commanded, b.eps.changes), (1, 1))

    def test_int08_radio_loses_arbitration(self):
        b = self.bus
        b.start()
        self.stop(8269)  # Y24's first A9 is ready at this same tick
        self.assertEqual(b.lost['radio'], 1)
        self.assertFalse(self.a.radio_live())
        b.work.drain.set_result(None)
        b.until(11000)
        self.assertEqual(self.a.sim_stop_state(), REPORTED)
        self.assertTrue(self.a.sim_fresh(EPS))
        self.assertFalse(self.a.sim_fresh(RADIO))
        self.a.sim_ready(0)
        self.assertTrue(self.a.sim_recover())
        b.probe(2)
        b.until(14500)
        self.assertTrue(self.a.sim_fresh(RADIO) and self.a.radio_live())
        self.a.radio_reset(45)
        b.until(18000)
        self.assertFalse(self.a.sim_fresh(RADIO) or self.a.radio_live())

    def test_int09_final_missing_or_faulted(self):
        for fault in (False, True):
            with self.subTest(fault=fault):
                self.bus = b = Bus(self.g)
                b.start(power=True)
                self.stop(8120)
                if not fault:
                    b.drop.add(0x691)  # successful local echo, no receipt at A
                b.work.drain.set_result(None)
                b.until(8400)
                self.assertEqual(b.payload.stage, 'simulated')
                if fault:
                    self.assertEqual(self.g.sim_stop_state(), REPORTED)
                    stamp = self.g.sim_saved_at()
                    b.eps.observe_saved(b.eps.cycle, self.g.sim_stop_id(), stamp)
                    b.eps.inputs['bus_off'] = 1
                self.g.sim_delay(500)
                b.eps.cut_delay_ms = 500
                b.until(24000)
                self.assertEqual(self.g.sim_stop_state(), REPORTED if fault else UNKNOWN)
                self.assertEqual(self.g.sim_command(0, b.now, 1), WHY['SHUTDOWN'])
                self.assertEqual((b.eps.commanded, b.eps.changes), (1, 1))

    def test_int10_congestion_and_overflow(self):
        for route, limit in [(0x6a1, 48), (0x691, 16)]:
            with self.subTest(route=route):
                self.bus = b = Bus(self.a)
                b.start()
                b.inject.extend((t, 0x755, b'load') for t in range(8650, 8730))
                self.stop(8730)
                self.assertEqual(b.stats()['peak_100ms'], 75)  # saturation
                for _ in range(limit+1):
                    self.a.sim_receive(route, b'overload', 8, b.now)
                b.tick()
                self.assertTrue(b.offline)
                self.assertEqual(self.a.sim_stop_state(), UNKNOWN)
                self.assertEqual(b.stats(EPS if route == 0x6a1 else 0)['drops'], 1)
                self.assertFalse(self.a.monitor_probe(b.now))

    def test_int11_bus_off_and_explicit_recovery(self):
        b = self.bus
        b.start()
        b.until(8120)
        self.a.sim_bus_off()
        b.until(11500)
        self.assertEqual(b.stats()['state'], 0)
        self.assertFalse(self.a.sim_probe(1, b.now))
        self.assertFalse(self.a.radio_live())
        b.boot(primary_only=True)
        b.until(12500)
        self.assertFalse(any(t >= 8120000 for t, *_ in b.trace))
        b.probe(1)
        b.until(16700)
        self.assertTrue(self.a.sim_fresh(EPS))
        self.assertFalse(self.a.sim_fresh(PAYLOAD))
        self.assertFalse(self.a.sim_stop(b.now))

    def transfer(self):
        old = self.bus
        old.start()
        old.until(8120)
        old.offline = True
        # Replace the assignment and peer configuration with A retired.
        # Boot the retired record in isolation to update A's journal.
        b = Bus(self.b, pair=PAIR.transfer('A'), journals=old.journals, monitor_connected=False)
        b.start()
        self.assertEqual(b.stats()['boot'], 0x2801)
        self.assertEqual(self.b.monitor_boot_seen(), 0)
        self.assertFalse(self.b.monitor_probe(b.now))
        self.assertTrue(all(self.b.sim_fresh(r) for r in (EPS, RADIO, PAYLOAD)))
        return b

    def test_int12_isolated_transfer(self):
        b = self.transfer()
        b.until(12000)
        self.assertFalse(b.payload_failures)
        self.assertFalse(any(source == 'ihu_a' for *_, source in b.trace))
        self.assertTrue(self.b.radio_live())
        self.assertEqual(b.payload.origin, 0x2801)
        self.assertEqual(b.eps.origin, 0x2801)

    def test_int12_retired_probe_and_recovery(self):
        b = self.transfer()
        retired = struct.pack('>BBHI', 1, 1, 77, self.bus.stats()['boot'])
        b.inject.append((8200, 0x700, retired))
        b.until(8203)
        self.assertEqual(b.payload_failures, [(8201, 'conflicting D04 assignment')])
        self.assertEqual(b.payload.stage, 'failed')
        self.assertFalse(self.b.radio_live())
        self.assertEqual(b.eps.origin, 0x2801)
        self.assertFalse(any(us > 8200000 and route == 0x701 for us, route, *_ in b.trace))
        b.until(12000)
        for route in (RADIO, PAYLOAD):
            self.assertFalse(self.b.sim_fresh(route))
            self.assertEqual(b.stats(route)['timeout'], 3)
        self.assertTrue(self.b.sim_fresh(EPS))
        self.assertFalse(self.b.sim_stop(b.now))
        self.assertFalse(any(us > 8200000 and r == 0x700 for us, r, *_ in b.trace))
        self.b.sim_ready(0)
        b.probe(2)
        b.until(14760)
        b.start_payload(45)
        self.b.sim_ready(1)
        b.probe(4)
        b.until(18000)
        self.assertTrue(self.b.radio_live() and b.payload.identified)
        self.assertEqual(b.payload.origin, 0x2801)
        self.assertTrue(all(self.b.sim_fresh(r) for r in (EPS, RADIO, PAYLOAD)))
        self.assertEqual((b.eps.changes, b.eps.commanded), (0, 0))
        self.assertFalse(any(r in (0x690, 0x691) for _, r, *_ in b.trace))

    def test_int12_retired_service_requests(self):
        b = self.transfer()
        former = self.bus.stats()['boot']
        for i, (route, kind, peer) in enumerate([(0x6a0, 0xa0, 42), (0x690, 0xa4, 44),
                                                (0x710, 0xa8, 43)]):
            p = Packet(kind, former, former, 100+i, struct.pack('>I', peer))
            b.inject.extend((8120+i*30+j*3, route, data) for j, data in enumerate(fragments(p)))
        b.until(8240)
        self.assertEqual(b.payload.dropped, 1)
        self.assertFalse(b.work.closed)
        self.assertFalse(self.b.radio_live())
        self.assertEqual((b.eps.origin, b.eps.changes), (0x2801, 0))
        self.assertEqual({source for us, _, _, source in b.trace if us >= 8120000}, {'inject'})

    def test_int13_endurance(self):
        fast = endurance(self.a, 61)
        self.assertEqual(fast['failures'], [])
        self.assertEqual(fast, endurance(self.a, 61, fast=False))
        self.assertEqual(fast['frames'], 61*77)
