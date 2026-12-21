"""Host-only tests. No CAN, USB, RF, switches or board access."""
import ctypes as ct
from pathlib import Path
import struct
import subprocess
import sys
import tempfile
import unittest

HERE = Path(__file__).resolve().parent
PEER = HERE.parent
FW = PEER.parents[1]
EA = FW / 'ihu/engineering_a'
sys.path.insert(0, str(FW.parent))
from firmware.eps.bench import health
from firmware.payload.protocol import Packet, Reassembler, fragments

BOOT = (42).to_bytes(4, 'big')
A = 4096


class FixtureTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        tmp = tempfile.TemporaryDirectory()
        cls.addClassCleanup(tmp.cleanup)
        cls.path = path = Path(tmp.name)
        (path/'build_identity.h').write_text(
            '#define FW_VERSION "0.1.0"\n#define FW_MAJOR 0\n#define FW_MINOR 1\n'
            '#define FW_PATCH 0\n#define FW_DIRTY 1\n#define FW_GIT "' + 'ab'*20 + '"\n')
        cls.cc = ['cc', '-std=c11', '-O1', '-Wall', '-Wextra', '-Werror',
                  '-DBQ02_REVISION=1', '-I', path, '-I', FW/'comms_transport',
                  '-I', PEER, PEER/'responder.c', PEER/'telemetry.c']
        lib = path/'peer.so'
        subprocess.run([*cls.cc, '-shared', '-fPIC', HERE/'adapter.c', '-o', lib], check=True)
        cls.c = ct.CDLL(str(lib))
        for name in ('receive', 'sent', 'reset_peer', 'bq_health'):
            getattr(cls.c, name).restype = None

    def test_lc3103_single_shot(self):
        source = FW/'ihu/lc3103_probe'
        binary = self.path/'probe'
        subprocess.run([*self.cc, '-fsanitize=address,undefined', '-fno-sanitize-recover=all',
                        source/'probe.c', source/'test_probe.c', '-o', binary], check=True)
        subprocess.run([binary], check=True, timeout=10)

    def test_controller_and_ihu(self):
        for name in ('pico/stdlib.h', 'pico/rand.h', 'pico/stdio_usb.h',
                     'hardware/watchdog.h', 'hardware/spi.h'):
            header = self.path/name
            header.parent.mkdir(exist_ok=True)
            header.write_text('#include "pico_mock.h"\n')
        binary = self.path/'controller'
        subprocess.run([*self.cc, '-I', HERE, '-I', EA, '-DIHU_ENGINEERING_A',
                        '-fsanitize=address,undefined', '-fno-sanitize-recover=all',
                        HERE/'test_peer.c', FW/'comms_transport/mcp25625.c',
                        EA/'authority.c', EA/'traffic.c', EA/'eps_health.c',
                        FW/'ihu/tests/engineering_a_power.c', '-o', binary], check=True)
        result = subprocess.run([binary], text=True, stdout=subprocess.PIPE, timeout=60)
        self.assertEqual(result.returncode, 0, result.stdout)
        self.assertIn('PASS controls', result.stdout)

    def setUp(self):
        self.c.reset_peer()
        self.buf = ct.create_string_buffer(8)

    def next(self, t):
        f = self.c.next_frame(t, self.buf)
        if f:
            return f >> 8, self.buf.raw[:f & 255]

    def probe(self, t=0, origin=A, nonce=1, node=1):
        query = struct.pack('>BBHI', 1, node, nonce, origin)
        self.c.receive(0x700, query, len(query), t)
        reply = self.next(t)
        if reply:
            self.assertEqual(reply, (0x701, query[:4] + BOOT))
            self.c.sent(t, 1)
        return reply

    def feed(self, packet, t, step=2, route=0x6a0):
        for i, frame in enumerate(fragments(packet)):
            self.c.receive(route, frame, len(frame), t + i*step)
        return t + i*step

    def exchange(self, kind, req, t, body=b'', origin=A):
        now = self.feed(Packet(kind, origin, origin, req, body), t)
        r = Reassembler(0x6a1)
        for _ in range(40):
            frame = self.next(now)
            if not frame:
                return None
            self.assertIsNone(self.next(now))  # one outstanding MCP buffer
            result = r.feed(*frame, now/1000)
            self.c.sent(now, 1)
            self.assertIsNone(self.next(now+1))
            if result:
                self.assertEqual((result.sender, result.origin, result.request), (42, origin, req))
                return result
            now += 2
        self.fail('unbounded reply')

    def session(self, t=0):
        self.assertTrue(self.probe(t))
        self.assertEqual(self.exchange(1, 1, t+100).kind, 2)
        identity = self.exchange(0x18, 2, t+200)
        self.assertEqual(identity.kind, 0x19)
        self.assertEqual(identity.payload, bytes([0, 1, 0, 1]) + b'\xab'*20 + BOOT +
                         ((t+210) & 0xffffffff).to_bytes(4, 'big'))

    def test_dictionary_and_clocks(self):
        for now in (0, 999, 1000, 4999, 5000, 65536000, 0xffffffff):
            out = ct.create_string_buffer(96)
            self.c.bq_health(out, 65535, now)
            self.assertEqual(out.raw, health(65535, now))
            self.assertFalse(out[3][0] & 8)

    def test_authority_and_session(self):
        self.assertIsNone(self.exchange(1, 1, 0))
        for bad in (0, A-1, A+2043, A+2048, A*2):
            self.assertIsNone(self.probe(origin=bad))
        self.assertIsNone(self.probe(nonce=0))
        self.assertIsNone(self.probe(node=2))
        self.session()
        self.assertIsNone(self.probe(300))
        self.assertIsNone(self.exchange(0xa0, 3, 400, BOOT, A+1))
        self.assertTrue(self.probe(500, origin=A+1))
        self.assertIsNone(self.probe(600, nonce=2))
        self.assertIsNone(self.exchange(0xa0, 4, 700, BOOT, A+1))
        self.assertEqual(self.exchange(1, 1, 800, origin=A+1).kind, 2)

    def test_read_only_and_duplicate(self):
        self.session()
        for i, body in enumerate((b'\0', b'\1')):
            err = self.exchange(0xa2, 3+i, 300+i*100, BOOT+body+b'\0'*3)
            self.assertEqual((err.kind, err.payload), (0x7f, b'\x02'))
        self.assertEqual(self.exchange(0xa0, 5, 600, bytes(4)).kind, 0x7f)
        p = self.exchange(0xa0, 6, 700, BOOT)
        self.assertEqual((p.kind, p.payload), (0xa1, health(1, 712)))
        self.assertEqual(self.exchange(0xa0, 6, 900, BOOT), p)
        self.assertIsNone(self.exchange(0xa2, 6, 1100, BOOT))
        self.assertIsNone(self.exchange(0xa0, 5, 1200, BOOT))
        self.assertEqual(self.exchange(0xa0, 65542, 1300, BOOT).payload, health(2, 1312))
        self.assertEqual(self.c.reports(), 2)

    def test_rejection_preserves_accepted_history(self):
        self.session()
        original = self.exchange(0xa0, 3, 1000, BOOT)
        for i, (kind, body, reason) in enumerate(((0xa0, bytes(4), 3), (0xa2, BOOT+bytes(4), 2))):
            rejected = self.exchange(kind, 1000000+i, 1500+200*i, body)
            self.assertEqual((rejected.kind, rejected.payload), (0x7f, bytes([reason])))
            self.assertEqual(self.exchange(0xa0, 3, 1600+200*i, BOOT), original)
        self.assertEqual(self.exchange(0xa0, 4, 2000, BOOT).payload, health(2, 2012))
        self.assertTrue(self.probe(2750, nonce=2))
        self.assertEqual(self.exchange(1, 5, 3000).kind, 2)

    def test_discovery_does_not_revive_stale_health_session(self):
        self.session()
        self.assertEqual(self.exchange(0xa0, 3, 1000, BOOT).kind, 0xa1)
        self.assertTrue(self.probe(4150, nonce=2))
        # The old session expires at 4250. Discovery alone grants no health.
        self.assertIsNone(self.exchange(0xa0, 4, 4250, BOOT))
        self.assertIsNone(self.exchange(0xa0, 3, 4300, BOOT))
        self.assertEqual(self.exchange(1, 5, 4400).kind, 2)
        self.assertEqual(self.exchange(0x18, 6, 4600).kind, 0x19)
        self.assertEqual(self.exchange(0xa0, 7, 4800, BOOT).payload, health(2, 4812))

    def test_discovery_and_hello_survive_old_expiry(self):
        self.session()
        # Identity started at 200. Cross its expiry with an in-flight
        # discovery reply, then cross another expiry during HELLO.
        q = struct.pack('>BBHI', 1, 1, 2, A)
        self.c.receive(0x700, q, 8, 3449)
        self.assertEqual(self.next(3449), (0x701, q[:4]+BOOT))
        self.c.sent(3451, 1)
        self.assertEqual(self.exchange(1, 3, 3700).kind, 2)
        self.assertTrue(self.probe(6750, nonce=3))
        self.assertEqual(self.exchange(1, 4, 6945).kind, 2)
        self.assertFalse(self.c.stopped())

    def test_rejected_and_repeated_requests_do_not_renew(self):
        self.session()
        p = self.exchange(0xa0, 3, 1000, BOOT)
        self.assertEqual(self.exchange(0xa0, 3, 3100, BOOT), p)
        self.assertEqual(self.exchange(0xa0, 4, 4000, bytes(4)).kind, 0x7f)
        self.assertIsNone(self.exchange(0xa0, 5, 4250, BOOT))
        self.assertTrue(self.probe(4500, nonce=2))
        self.assertIsNone(self.exchange(1, 6, 7500))  # HELLO window closed

    def test_malformed_and_partial(self):
        self.session()
        pkt = Packet(0xa0, A, A, 3, BOOT)
        frames = list(fragments(pkt))
        for index, items in enumerate((frames[1:], frames[:1]+frames, frames[::-1],
                                      [f[:2]+b'\x04'+f[3:] for f in frames],
                                      [frames[0][:-1]+b'\xff'] + frames[1:])):
            t = 300 + 300*index
            for frame in items:
                self.c.receive(0x6a0, frame, len(frame), t)
            self.assertIsNone(self.next(t))
        self.c.receive(0x6a0, frames[0], 8, 1900)
        for f in frames[1:]:
            self.c.receive(0x6a0, f, len(f), 2150)
        self.assertIsNone(self.next(2150))
        self.feed(pkt, 2200, route=0x710)
        self.assertIsNone(self.next(2250))
        self.assertEqual(self.exchange(0xa0, 3, 2300, BOOT).kind, 0xa1)

    def test_failure_or_deadline_never_commits(self):
        for outcome in ('timeout', 'fail', 'late'):
            self.setUp()
            self.session()
            t = self.feed(Packet(0xa0, A, A, 3, BOOT), 500)
            for _ in range(29):
                self.assertTrue(self.next(t))
                self.c.sent(t, 1)
                t += 2
            self.assertTrue(self.next(t))
            if outcome == 'timeout':
                self.assertIsNone(self.next(750))
            else:
                self.c.sent(750 if outcome == 'late' else t, outcome == 'late')
            self.assertTrue(self.c.stopped())
            self.assertEqual(self.c.reports(), 0)
            self.assertIsNone(self.probe(900, nonce=2))

    def test_busy_and_impossible_budget(self):
        self.session()
        query = Packet(0xa0, A, A, 3, BOOT)
        t = self.feed(query, 500)
        self.assertTrue(self.next(t))
        self.assertIsNone(self.probe(t+1, origin=A+1))
        self.feed(Packet(0xa0, A, A, 4, BOOT), t+2)
        self.c.sent(t+15, 1)
        for i in range(1, 30):
            now = t+15+2*i
            self.assertTrue(self.next(now))
            self.c.sent(now, 1)
        self.assertEqual(self.c.reports(), 1)
        # 6 request intervals of 32 ms + 29 reply intervals of 2 ms = 250.
        late = self.feed(Packet(0xa0, A, A, 4, BOOT), 800, step=32)
        self.assertIsNone(self.next(late))
        self.assertTrue(self.c.stopped())
        self.assertEqual(self.c.reports(), 1)

    def test_expiry_and_timer_wrap(self):
        self.session(0xffffff00)
        self.assertEqual(self.exchange(0xa0, 3, 100, BOOT).kind, 0xa1)
        self.assertEqual(self.exchange(0xa0, 4, 3100, BOOT).kind, 0xa1)
        self.assertIsNone(self.exchange(0xa0, 5, 6350, BOOT))
        self.assertTrue(self.probe(6500, nonce=2))
        self.assertIsNone(self.exchange(0xa0, 6, 6600, BOOT))
        self.assertEqual(self.exchange(1, 7, 6700).kind, 2)


if __name__ == '__main__':
    unittest.main()
