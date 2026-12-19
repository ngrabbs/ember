"""Cross-check the proposed Rev B dictionary and offline CAN peer."""
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[3]))
from firmware.eps.bench import BenchEPS, SERVICE, health
from firmware.payload.protocol import Packet, Reassembler, fragments
from ground.ember.codec import DICTIONARY, layout


class EPSBenchTests(unittest.TestCase):
    def setUp(self):
        self.eps = BenchEPS()
        self.query = bytes.fromhex('0101000100001000')
        self.expected = bytes.fromhex('0000002a')

    def exchange(self, packet, now=1000):
        reply = []
        for i, f in enumerate(fragments(packet)):
            reply.extend(self.eps.feed(0x6a0, f, now + i * 2))
        if not reply:
            return None
        reader = Reassembler(0x6a1)
        for i, (at, route, data) in enumerate(reply):
            self.assertEqual(route, 0x6a1)
            self.assertEqual(at, reply[0][0] + 2*i)
            result = reader.feed(route, data, at / 1000)
        self.assertEqual((result.sender, result.origin, result.request), (42, 4096, packet.request))
        if result.kind == 0xa1:
            self.assertEqual((len(list(fragments(packet))), len(reply)), (7, 30))
        return result

    def test_read_only(self):
        hello = Packet(1, 4096, 4096, 1)
        self.assertIsNone(self.exchange(hello, 100))
        self.assertFalse(self.eps.feed(0x700, bytes(8), 700))
        self.assertEqual(self.eps.feed(0x700, self.query, 750),
                         [(751, 0x701, self.query[:4] + self.expected)])
        self.assertEqual(self.exchange(hello).kind, 2)
        self.assertEqual(self.exchange(Packet(0xa0, 4096, 4096, 2, self.expected), 2000).kind, 0x7f)
        identity = self.exchange(Packet(0x18, 4096, 4096, 3), 3000)
        self.assertEqual((identity.kind, len(identity.payload), identity.payload[24:28]),
                         (0x19, 32, self.expected))
        for request, value in enumerate((0, 1), 4):
            body = self.expected + bytes([value, 0, 0, 0])
            self.assertEqual(self.exchange(Packet(0xa2, 4096, 4096, request, body),
                                           request * 1000).kind, 0x7f)
        self.assertEqual(self.exchange(Packet(0xa0, 4096, 4096, 6, bytes(4)), 6000).kind, 0x7f)
        query = Packet(0xa0, 4096, 4096, 7, self.expected)
        reply = self.exchange(query, 7000)
        self.assertEqual(reply.payload, health(1, 7012))
        self.assertFalse(reply.payload[3] & 8)  # PB15 stays low
        self.assertEqual(self.exchange(query, 8000), reply)
        self.assertIsNone(self.exchange(Packet(0xa2, 4096, 4096, 7, bytes(8)), 9000))
        self.assertIsNone(self.exchange(Packet(0xa0, 99, 99, 8, self.expected), 10000))
        self.assertIsNone(self.exchange(hello, 11000))

    def test_dictionary_vector(self):
        fields = SERVICE['fields']
        self.assertEqual(layout(fields).size, 96)
        self.assertEqual((SERVICE['rsnsi_microohms'], SERVICE['rsnsb_microohms']), (33000, 33000))
        self.assertFalse(any(m['name'] == 'EPS_REV_B_HEALTH' for m in DICTIONARY['messages']))
        # Fixed big-endian vector independent of any generated offsets.
        self.assertEqual(health(1, 3012), bytes.fromhex(
            '010204f70000000100000bc4000000000000000100000101'
            '0003000c00001e140f000f14febf00f200fd0000000000000000000000000000'
            '00000bc40000000000000000000000000000000000004e201770125cfc1803e834bc123403020001'))
