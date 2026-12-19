"""Trace checks against an actual integrated host run and damaged copies."""
from io import StringIO
from pathlib import Path
import struct
import sys
import tempfile
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[3]))
from firmware.ihu.tests.qualification.bus import build
from firmware.ihu.tests.qualification.example import capture
from firmware.ihu.tests.qualification.trace import analyze, read_csv, Window
from firmware.payload.protocol import Packet, fragments


def frames(route, packet, start=9000000):
    return [(start + 2000*i, route, frame, '?') for i, frame in enumerate(fragments(packet))]


class TraceTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            capture(build(tmp), root)
            with (root/'simulated.csv').open() as stream:
                cls.frames = list(read_csv(stream))
            cls.log = (root/'simulated.log').read_text()

    def report(self, log=None, **kwargs):
        lines = (self.log if log is None else log).splitlines()
        return analyze(self.frames, 4096, lines, **kwargs)

    def test_nominal_and_software_only(self):
        r = self.report()
        self.assertFalse(r['findings'])
        self.assertEqual(r['routine_1s']['frames'], 78)
        self.assertEqual(r['total_100ms']['frames'], 52)
        self.assertEqual(r['uart']['route_counter_maxima']['stop']['high'], 1)
        self.assertEqual(r['stops'][17]['accept_ms'], 41)
        self.assertEqual(r['stops'][17]['sof_10ms'], 'unverified')
        self.assertEqual(r['stops'][17]['shutdown'], 'unconfirmed')
        self.assertEqual(r['completed']['690'], 1)
        self.assertEqual(r['health_polls']['eps']['max_gap_us'], 1000000)
        self.assertEqual(r['health_polls']['payload']['count'], 1)
        self.assertEqual(r['max_first_to_last_sof_us']['690'], 40000)

    def test_aligned_sof_and_uncertainty(self):
        # first_tx_ms is confirmation. Even a very late value cannot move SOF.
        for delay, uncertainty, result in [(10000, 0, 'within_bound'), (10000, 1, 'unverified'),
                                          (10001, 0, 'late')]:
            log = self.log.replace('first_tx_ms=8021', 'first_tx_ms=8050')
            log = log.replace('accepted_ms=8061', 'accepted_ms=8073').replace('final_ms=8172',
                                                                           'final_ms=8184')
            r = self.report(log, offset=-delay, uncertainty=uncertainty)
            self.assertEqual(r['stops'][17]['sof_10ms'], result)
            self.assertEqual(bool(r['findings']['stop_sof_late']), result == 'late')
        self.assertIn('clock_or_event_mismatch', self.report(offset=1, uncertainty=0)['findings'])
        with self.assertRaises(ValueError):
            self.report(offset=0)

    def test_terminal_evidence(self):
        for old, new, key in [('peer=44', 'peer=45', 'uart_unmatched_stop'),
                              ('request=17', 'request=65553', 'uart_unmatched_stop'),
                              ('boot=4096', 'boot=4097', 'uart_primary_state'),
                              ('submitted_ms=8020', 'submitted_ms=7811', 'uart_stop_deadline'),
                              ('final_ms=8172', 'final_ms=23061', 'uart_stop_deadline'),
                              ('simulated=1', 'simulated=0', 'uart_stop_disagreement'),
                              ('cut=disabled', 'cut=enabled', 'uart_cut_inhibit'),
                              ('saved_reported', 'unknown', 'uart_stop_failure')]:
            with self.subTest(key=key):
                self.assertIn(key, self.report(self.log.replace(old, new))['findings'])
        no_final = [f for f in self.frames if f[1] != 0x691 or f[0] < 8150000]
        result = analyze(no_final, 4096, self.log.splitlines())
        self.assertIn('missing_final', result['findings'])
        self.assertIn('uart_stop_disagreement', result['findings'])
        no_accept = [f for f in self.frames if f[1] != 0x691 or f[0] >= 8150000]
        self.assertIn('reply_order_or_size', analyze(no_accept, 4096)['findings'])

    def test_acceptance_and_conflicting_terminal_evidence(self):
        log = self.log.replace('saved_reported', 'accepted').replace('final_ms=8172', 'final_ms=0')
        stop = self.report(log, offset=0, uncertainty=0)['stops'][17]
        self.assertEqual(stop['accept_ms'], 41)
        self.assertNotIn('drain_ms', stop)
        log = self.log + self.log.replace('submitted_ms=8020', 'submitted_ms=8019')
        r = self.report(log, offset=0, uncertainty=0)
        self.assertIn('uart_conflicting_stop', r['findings'])
        self.assertEqual(r['stops'][17]['sof_10ms'], 'unverified')

    def test_reprobe_and_fresh_status_required(self):
        for route, packet, issue in [
                (0x6a0, Packet(1, 4096, 4096, 35), 'hello_without_probe'),
                (0x690, Packet(0xa4, 4096, 4096, 36, struct.pack('>I', 44)), 'invalid_stop')]:
            extra = frames(route, packet, start=14000000)
            self.assertIn(issue, analyze(self.frames + extra, 4096)['findings'])

    def test_counter_and_inhibit_findings(self):
        log = self.log.replace('unavailable', '400/520').replace('drops=0', 'drops=2', 1)
        r = self.report(log + self.log.replace('unavailable', '415/310') +
                        'D08 switch=active physical=read_only\n'
                        'D09 live=1 tx_inhibited=0 rf_queue=0 fault=0\n')
        self.assertEqual(r['uart']['min_stack_free_words_can_console'], [400, 310])
        for key in ('uart_stop_drops', 'uart_eps_inhibit', 'uart_radio_inhibit'):
            self.assertIn(key, r['findings'])

    def test_malformed_and_duplicate(self):
        for change in ('gap', 'token', 'swap', 'duplicate', 'crc', 'truncate', 'fast'):
            damaged = list(self.frames)
            t, route, data, owner = damaged[-1]
            if change == 'gap':
                del damaged[-2]
            elif change == 'swap':
                damaged[-1] = (t, route, damaged[-2][2], owner)
            elif change == 'duplicate':
                damaged.append(damaged[-1])
            elif change == 'truncate':
                damaged.pop()
            elif change == 'fast':
                damaged[-1] = (damaged[-2][0]+1999, route, data, owner)
            else:
                body = bytearray(data)
                body[1 if change == 'token' else -2] ^= 1
                damaged[-1] = (t, route, bytes(body), owner)
            with self.subTest(change=change):
                self.assertTrue(analyze(damaged, 4096)['findings'])

    def test_allowlist_and_source(self):
        for route, kind, issue in [(0x6a0, 0xa2, 'forbidden_eps_switch'),
                                   (0x6a1, 0xa3, 'forbidden_eps_switch'),
                                   (0x710, 0x70, 'forbidden_request_or_phase'),
                                   (0x740, 0x98, 'forbidden_request_or_phase'),
                                   (0x752, 1, 'forbidden_id')]:
            packet = Packet(kind, 4096, 4096, 30, bytes(8))
            self.assertIn(issue, analyze(self.frames + frames(route, packet), 4096)['findings'])
        t, r, data, _ = self.frames[0]
        for source in ('?', 'ihu_b'):
            report = analyze([(t, r, data, source)] + self.frames[1:], 4096)
            self.assertEqual(report['unattributed_frames'], int(source == '?'))
            self.assertEqual(bool(report['findings']['unexpected_transmitter']), source == 'ihu_b')

    def test_discovery_and_full_request_id(self):
        reply = Packet(0xa9, 43, 4096, 65551, bytes(32))
        self.assertIn('duplicate_or_unmatched_reply',
                      analyze(self.frames + frames(0x711, reply), 4096)['findings'])
        tail = [(9000000, 0x700, struct.pack('>BBHI', 1, 2, 65535, 4096), 'ihu_a'),
                (9001000, 0x702, struct.pack('>BBHI', 1, 2, 65535, 45), 'radio')]
        self.assertIn('peer_boot_change', analyze(self.frames + tail, 4096)['findings'])
        self.assertIn('primary_boot_change', analyze(self.frames, 4097)['findings'])

    def test_rolling_windows(self):
        w = Window(100000)
        for t in (99999, 100000, 199999):
            w.add(t)
        self.assertEqual(w.peak, 2)
        for count, spacing, review in [(74, 1200, False), (75, 1200, True),
                                       (185, 5000, False), (186, 5000, True)]:
            stream = ((i*spacing, -1, b'', '?') for i in range(count))
            r = analyze(stream, 4096)
            self.assertEqual(r['findings']['bus_error'], count)
            self.assertEqual(bool(r['findings']['load_review']), review)

    def test_reject_invalid_input(self):
        for data in ('', 'time_us,can_id,data,source\n0,701,bad,?\n',
                     'time_us,can_id,data,source\n0,700,00\n'):
            with self.assertRaises(ValueError):
                list(read_csv(StringIO(data)))
        with self.assertRaises(ValueError):
            analyze(self.frames[::-1], 4096)
        with self.assertRaises(ValueError):
            self.report('D04 node=1')
        self.assertIn('empty_trace', analyze([], 4096)['findings'])
