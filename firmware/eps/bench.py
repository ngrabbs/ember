"""Offline EPS Rev B peer. Run from the repo root with python3 -m firmware.eps.bench.

Feed simulated standard data frames with monotonic millisecond timestamps.
Returns (time_ms, identifier, data) tuples. No bus, peripherals or power control.
"""
import struct
from firmware.payload.protocol import Packet, Reassembler, fragments
from ground.ember.codec import DICTIONARY, pack_fields

SERVICE = DICTIONARY['can_services']['EPS_REV_B_HEALTH']


def health(sequence, uptime, **overrides):
    """Synthetic inputs only. An ADC conversion occurs every five seconds."""
    values = dict.fromkeys((f['name'] for f in SERVICE['fields']), 0)
    values.update(version=1, revision=2, controller_can=4, levels=0xf7,
                  uptime_ms=uptime & 0xffffffff, controller_sequence=sequence,
                  pack_quality=1, pack_sequence=(uptime // 1000) & 0xffff,
                  pack_age_ms=uptime % 1000, pack_mv=7700, group1_mv=3840,
                  group2_mv=3860, net_ma=-321, ts1_dC=242, ts2_dC=253,
                  discharge_allowed=1, charger_quality=1,
                  charger_sequence=(uptime // 5000) & 0xffff,
                  charger_age_ms=uptime % 5000, raw_chem_cells=0x0302,
                  raw_telemetry_status=1, raw_vin=6000, raw_vout=4700,
                  raw_vbat=20000, raw_iin=1000, raw_ibat=(-1000 & 0xffff),
                  raw_die_temp=13500, raw_thermistor_voltage=0x1234)
    values.update(overrides)
    return pack_fields(SERVICE['fields'], values)


RESPONSE_MS = 250
PACING_MS = 2


class BenchEPS:
    def __init__(self, boot=42):
        if not 0 < boot <= 0xffffffff:
            raise ValueError('nonzero EPS boot required')
        self.boot = boot
        self.reader = Reassembler(SERVICE['request_id'])
        self.origin = None
        self.identified = False
        self.last = self.reply = None
        self.sequence = 0
        self.started = self.free_at = 0

    def _response(self, p, now):
        """Preview without advancing session, conversion or duplicate state."""
        if p.version != 1 or p.origin != p.sender or len(p.payload) > 128:
            return None
        if self.last and p.request <= self.last.request:
            return self.reply if p == self.last else None
        if p.origin != self.origin:
            return None
        if p.kind == 1 and not p.payload:
            kind, body = 2, b''
        elif self.last is None:
            return None
        elif p.kind == 0x18 and not p.payload:
            # Synthetic version and Git bytes, explicitly dirty.
            kind, body = 0x19, struct.pack('>BBBB20sII', 0, 0, 1, 1, bytes(range(20)),
                                            self.boot, now & 0xffffffff)
        elif (p.kind == SERVICE['query_type'] and self.identified and
              p.payload == self.boot.to_bytes(4, 'big')):
            kind = SERVICE['report_type']
            body = health((self.sequence + 1) & 0xffff, now)
        else:
            # Includes ON, OFF, reset and fault-clear attempts. No mutators.
            kind, body = 0x7f, bytes([2 if p.kind != SERVICE['query_type'] else 3])
        return Packet(kind, self.boot, p.origin, p.request, body)

    def feed(self, can_id, data, now):
        if can_id == 0x700 and len(data) == 8:
            version, node, nonce, sender = struct.unpack('>BBHI', data)
            if version == 1 and node == SERVICE['node'] and nonce and sender:
                if sender != self.origin:
                    self.origin = sender
                    self.identified = False
                    self.last = self.reply = None
                    self.reader = Reassembler(SERVICE['request_id'])
                return [(now + 1, 0x701, data[:4] + self.boot.to_bytes(4, 'big'))]
        if can_id != SERVICE['request_id'] or now < self.free_at:
            return []
        if self.reader.active and now - self.started >= RESPONSE_MS:
            self.reader = Reassembler(SERVICE['request_id'])
        if not self.reader.active:
            self.started = now
        p = self.reader.feed(can_id, data, now / 1000)
        reply = self._response(p, now) if p else None
        if not reply:
            return []
        stream = [(now + 1 + i * PACING_MS, SERVICE['reply_id'], frame)
                  for i, frame in enumerate(fragments(reply))]
        last_at = stream[-1][0]
        if last_at - self.started >= RESPONSE_MS:
            return []
        self.free_at = last_at + PACING_MS
        self._commit(p, reply, now)
        return stream

    def _commit(self, p, reply, now):
        """Commit only once the complete reply fits the response budget."""
        # A rejected request (including one targeting another EPS boot)
        # has no place in the accepted request history or duplicate cache.
        if reply.kind != 0x7f and p != self.last:
            if reply.kind in (2, 0x19):
                self.identified = reply.kind == 0x19
            elif reply.kind == SERVICE['report_type']:
                self.sequence = (self.sequence + 1) & 0xffff
            self.last, self.reply = p, reply


if __name__ == '__main__':
    peer = BenchEPS()
    print('Synthetic CAN A exchange, time in ms, hex ID and data')
    for start, route, frames in [
            (750, 0x700, [struct.pack('>BBHI', 1, 1, 1, 4096)]),
            (1000, 0x6a0, fragments(Packet(1, 4096, 4096, 1))),
            (2000, 0x6a0, fragments(Packet(0x18, 4096, 4096, 2))),
            (3000, 0x6a0, fragments(Packet(0xa0, 4096, 4096, 3, bytes.fromhex('0000002a'))))]:
        for i, frame in enumerate(frames):
            at = start + i * 2
            print(at, f'{route:03X}', frame.hex())
            for reply_at, reply_id, data in peer.feed(route, frame, at):
                print(reply_at, f'{reply_id:03X}', data.hex())
