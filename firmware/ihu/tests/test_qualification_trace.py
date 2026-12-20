"""Trace checks against an actual integrated host run and damaged copies."""
from dataclasses import replace
from io import StringIO
from pathlib import Path
import struct
import sys
import tempfile
import unittest
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[3]))
from firmware.eps.bench import health
from firmware.ihu.tests.qualification.health import EPSReports
from firmware.ihu.tests.qualification.bus import Bus, build, EPS, RADIO, PAYLOAD
from firmware.ihu.tests.qualification.example import capture
from firmware.ihu.tests.qualification.trace import analyze, read_csv, read_releases, Window
from firmware.payload.protocol import Packet, fragments


def frames(route, packet, start=9000000):
    return [(start + 2000*i, route, frame, '?') for i, frame in enumerate(fragments(packet))]


def field(packet, offset, data):
    body = packet.payload
    return replace(packet, payload=body[:offset]+data+body[offset+len(data):])


def rewrite(rows, transform):
    """Change complete packets without disturbing interleaved fragments."""
    result, packets = list(rows), {}
    for index, (_, route, data, _) in enumerate(rows):
        if 0x700 <= route <= 0x704:
            continue
        group = packets.setdefault(route, [])
        group.append(index)
        if data[0] & 2:
            packet = Packet.decode(b''.join(rows[i][2][4:] for i in group))
            for i, part in zip(group, fragments(transform(packet)), strict=True):
                time, _, _, sender = rows[i]
                result[i] = time, route, part, sender
            group.clear()
    return result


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

    def test_live_mode_never_counts_as_simulated(self):
        peer = 0x8000002c
        boot = struct.pack('>I', peer)

        def live(p):
            if p.kind == 0xa4:
                return replace(p, payload=boot)
            if p.sender != 44:
                return p
            p = replace(p, sender=peer)
            if p.kind == 0x19:
                return field(field(p, 3, b'\0'), 24, boot)
            if p.kind == 0x95:
                flags = (int.from_bytes(p.payload[12:16], 'big') & ~256) | 128
                return field(field(p, 4, boot), 12, struct.pack('>I', flags))
            if p.kind in (0xa5, 0xa6):
                return field(field(p, 4, boot), 1, bytes([p.payload[1] & 127]))
            return p

        rows = [(t, r, d[:4]+boot if r == 0x704 else d, s)
                for t, r, d, s in rewrite(self.frames, live)]
        for build_mode in (None, 0, 1):
            log = self.log.replace('peer=44', f'peer={peer}').replace('simulated=1', 'simulated=0')
            log = log.replace('live_build=0', f'live_build={build_mode}') if build_mode is not None else ''
            result = analyze(rows, 4096, log.splitlines())
            self.assertNotIn('690', result['completed'])
            for issue in ('live_payload_peer', 'live_stop'):
                self.assertIn(issue, result['findings'])
            if build_mode is not None:
                issue = 'uart_live_build' if build_mode else 'uart_build_disagreement'
                self.assertIn(issue, result['findings'])
        self.assertIn('uart_live_build', self.report(self.log.replace('live_build=0', 'live_build=1'))['findings'])
        evidence = self.report(self.log + f'D07 payload boot={peer}\nD07 live=1 layout=2 simulated=0\n')
        self.assertIn('uart_live_payload_peer', evidence['findings'])
        self.assertIn('uart_live_payload_health', evidence['findings'])

    def test_health_screen_matches_ihu_receiver(self):
        # Re-encode with correct CRCs, preserving sender echo at the peer.
        with tempfile.TemporaryDirectory() as tmp:
            c = build(tmp)
        for route, request, offset, value, issue in [
                (RADIO, 14, 26, bytes(3), 'radio_status_or_inhibit'),
                (EPS, 13, 18, b'\0\4', 'eps_controller_sequence'),
                (PAYLOAD, 15, 16, b'\xff'*4, 'bad_payload_status')]:
            with self.subTest(issue=issue):
                rows = rewrite(self.frames, lambda p: field(p, offset, value)
                               if p.request == request and p.sender != 4096 else p)
                changes = {(r[0]//1000, r[1]): r[2] for r, old in zip(rows, self.frames) if r != old}
                b = Bus(c)
                receive = c.sim_receive

                def deliver(can_id, data, size, now):
                    data = changes.pop((now-1, can_id), data)
                    receive(can_id, data, size, now)

                with patch.object(c, 'sim_receive', deliver):
                    b.start()
                self.assertFalse(changes)
                self.assertEqual(b.stats(route)['bad'], 1)
                self.assertFalse(c.sim_fresh(route))
                result = analyze(rows, 4096)
                self.assertIn(issue, result['findings'])
                if route == PAYLOAD:
                    self.assertFalse(c.sim_stop(b.now))
                    self.assertIn('invalid_stop', result['findings'])

    def test_eps_sources_and_rebaseline(self):
        for pack, charger, expected in [(2899, 6399, []),
                                        (2900, 6400, ['eps_pack_stale', 'eps_charger_stale'])]:
            issues = []
            eps = EPSReports()
            body = health(65535, 10000, pack_age_ms=pack, charger_age_ms=charger)
            self.assertTrue(eps.observe(body, True, 0, 100000, issues.append))
            self.assertEqual(issues, expected)
        issues = []
        self.assertTrue(eps.observe(health(0, 15000), False, 1000000, 1100000, issues.append))
        self.assertFalse(issues)
        self.assertTrue(eps.observe(health(0, 15000), True, 2000000, 2100000, issues.append))
        self.assertTrue(eps.last['baseline'])
        self.assertTrue(eps.observe(health(1, 15000), False, 3000000, 3100000, issues.append))
        self.assertEqual(issues, ['eps_pack_unqualified', 'eps_charger_unqualified'])
        issues.clear()
        self.assertTrue(eps.observe(health(2, 20000), False, 4000000, 4100000, issues.append))
        self.assertFalse(issues)
        eps.observe(health(3, 20000, pack_mv=10, raw_vbat=100), False, 5000000, 5100000, issues.append)
        self.assertIn('eps_pack_conflict', issues)
        self.assertIn('eps_charger_conflict', issues)

    def test_radio_timing_and_receive_session(self):
        trial = rewrite(self.frames, lambda p: field(p, 26, bytes.fromhex('40ae81'))
                        if p.kind == 0xa9 else p)
        self.assertFalse(analyze(trial, 4096)['findings'])
        muted = rewrite(self.frames, lambda p: field(field(p, 2, b'\0'), 4, b'\xff')
                        if p.kind == 0xa9 else p)
        self.assertIn('radio_status_or_inhibit', analyze(muted, 4096)['findings'])
        expired = [(t + 4000000 if t >= 6000000 else t, r, d, s) for t, r, d, s in self.frames]
        self.assertIn('radio_lease_expired', analyze(expired, 4096)['findings'])

    def test_payload_uptime_and_cross_lane_replay(self):
        later = [(t+2000000, r, d, s) for t, r, d, s in self.frames
                 if r in (0x740, 0x741) and t >= 7500000]
        later = rewrite(later, lambda p: replace(p, request=19))
        prior = [row for row in self.frames if row[0] < 8000000]
        self.assertIn('payload_uptime', analyze(prior + later, 4096)['findings'])
        for request in (15, 65551):
            rows = rewrite(self.frames, lambda p: replace(p, request=request) if p.request == 17 else p)
            result = analyze(rows, 4096)
            self.assertEqual('duplicate_or_old_request' in result['findings'], request == 15)
            self.assertEqual(result['completed']['690'], int(request != 15))

    def test_reply_boundary_and_unverified_timing(self):
        early = sorted((t-14500 if r == 0x691 and t < 8100000 else t, r, d, s)
                       for t, r, d, s in self.frames)
        self.assertIn('premature_reply', analyze(early, 4096)['findings'])
        late = sorted((t+70000000 if r == 0x691 and t > 8100000 else t, r, d, s)
                      for t, r, d, s in self.frames)
        result = analyze(late, 4096)
        self.assertIn('final_wire_late', result['findings'])
        self.assertEqual(result['stops'][17]['final_timing'], 'late')
        self.assertNotIn('690', result['completed'])
        self.assertEqual(analyze(self.frames, 4096)['stops'][17]['final_timing'], 'unverified')
        self.assertEqual(self.report()['stops'][17]['final_timing'], 'within_bound')

    def test_uart_release_and_load_correlation(self):
        line = 'D12 queued=0 ready=1 peak_1s=186 peak_100ms=75 excess=1/1\n'
        self.assertIn('uart_load_review', self.report(self.log + line)['findings'])
        header = 'primary_boot,peer_boot,route,request,release_ms\n'
        releases = read_releases(StringIO(header + '4096,42,eps,16,8000\n'), 4096)
        for stamp, outcome in [(8249, 'within_bound'), (8250, 'late')]:
            log = self.log.replace('D12 eps high', f'D12 eps sample=16 at_ms={stamp} boot=42 fresh=1 high')
            result = self.report(log, releases=releases, offset=0, uncertainty=0)
            self.assertEqual(result['uart']['health_timing']['eps'][outcome], 1)
            self.assertEqual('health_deadline' in result['findings'], stamp == 8250)
            self.assertEqual(self.report(log)['uart']['health_timing']['eps']['unverified'], 6)
            self.assertIn('uart_historical_sample', self.report(log.replace('fresh=1', 'fresh=0'))['findings'])
            self.assertIn('uart_sample_disagreement', self.report(log.replace('boot=42', 'boot=43'))['findings'])
        with self.assertRaises(ValueError):
            read_releases(StringIO(header + '4097,42,eps,16,8000\n'), 4096)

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
