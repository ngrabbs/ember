"""D07 attended bench responder. One CAN owner, two bounded lanes, no camera commands."""
from dataclasses import dataclass
import struct

if __package__:
    from . import protocol as can
else:
    import protocol as can

STOP_TX, STOP_RX = 0x690, 0x691
STOP, ACCEPT, SAVED = 0xa4, 0xa5, 0xa6
HEALTH = struct.Struct('>BBBBIIIIIhH')
PROGRESS = struct.Struct('>BBHI')
IDLE, BUSY, STOPPING, FAULT = range(1, 5)
CAMERAS, STORAGE, WORKER, CAPTURE, WRITES, HOT, INHIBITED, PROFILE, SIMULATED, CAPABLE = (
    1 << bit for bit in range(10))
CLOSED, DRAINED, SYNCED, OFF_NEXT, SIM_REPLY = 1, 2, 4, 8, 128
SHORT_MS, STALE_MS, ECHO_MS, GAP_MS = 250, 3000, 50, 2


@dataclass(frozen=True)
class Sample:
    free_mib: int = 0xffffffff
    temp_dc: int = -32768
    fault: int = 0
    flags: int = 0
    completed: int = 0
    profile: int = 0


class Lane:
    """One complete reply or nothing. Confirmation advances exactly one fragment."""
    def __init__(self, route):
        self.reader = can.Reassembler(route)
        self.start = self.ready = 0
        self.frames = []
        self.pending = None

    def read(self, route, data, now):
        if self.reader.active and now >= self.start + SHORT_MS:
            self.reader = can.Reassembler(route)
        if not self.reader.active:
            self.start = now
        return self.reader.feed(route, data, now / 1000)

    def queue(self, route, frames, kind, deadline):
        if self.frames:
            raise RuntimeError('occupied response lane')
        self.frames = [(route, frame) for frame in frames]
        self.kind, self.deadline = kind, deadline

    def check(self, now):
        if self.frames and (now >= self.deadline or
                            (self.pending is not None and now >= self.pending + ECHO_MS)):
            raise TimeoutError('response or TX confirmation deadline')

    def take(self, now):
        if self.frames and self.pending is None and now >= self.ready:
            self.pending = now
            return self.frames[0]

    def confirm(self, frame, now):
        self.check(now)
        if self.pending is None or frame != self.frames[0]:
            raise RuntimeError('unmatched local TX confirmation')
        self.pending = None
        self.frames.pop(0)
        self.ready = now + GAP_MS
        return self.kind if not self.frames else None


class Peer:
    """All times are monotonic milliseconds. A transport error terminates the run."""
    def __init__(self, identity, boot, revision, primary, start, work, *,
                 poweroff=None, verified_7w=False, final_ms=None):
        if not 1 <= revision <= 0xffffe or primary not in ('A', 'B') or not 0 < boot <= 0xffffffff:
            raise ValueError('D04 configuration or payload boot')
        self.prefix = (revision << 12) | ((primary == 'B') << 11)
        # A4 carries only a boot ID. Disjoint namespaces bind its intended mode.
        if bool(boot >> 31) != (poweroff is not None):
            raise ValueError('boot and poweroff mode disagree')
        version = bytes(int(v) for v in identity['version'].split('.'))
        sha = bytes.fromhex(identity['git'])
        if len(version) != 3 or len(sha) != 20 or identity['dirty'] not in (0, 1):
            raise ValueError('firmware identity')
        self.identity = version + bytes([identity['dirty']]) + sha
        if poweroff is not None and (not verified_7w or final_ms is None or identity['dirty']):
            raise ValueError('require clean export, verified 7 W and explicit observation budget')
        self.final_ms = 15000 if final_ms is None else final_ms
        if not 1 <= self.final_ms <= 60000:
            raise ValueError('observation budget')
        self.boot, self.start, self.work = boot, start, work
        self.poweroff, self.verified_7w = poweroff, verified_7w
        self.control, self.routine = Lane(STOP_TX), Lane(can.REQUEST_ID)
        self.origin = self.nonce = self.last = 0
        self.hello = self.identified = self.probed = False
        self.health_until = self.probe_until = 0
        self.capable = False
        self.stage = 'open'
        self.dropped = 0

    def _configured(self, sender):
        return sender & ~0x7ff == self.prefix and sender & 0x7ff < 2043

    def _probe(self, data, now):
        if len(data) != 8:
            return
        version, node, nonce, origin = struct.unpack('>BBHI', data)
        if version != 1 or not nonce or not origin or node not in (1, 2, 4):
            return
        if not self._configured(origin):
            if self.origin:
                raise RuntimeError('conflicting D04 assignment')
            return
        if origin < self.origin or (origin == self.origin and nonce <= self.nonce):
            return
        if origin != self.origin:
            if self.stage != 'open' or self.routine.frames:
                raise RuntimeError('authority changed during transaction')
            self.origin, self.last = origin, 0
            self.hello = self.identified = self.probed = False
            self.health_until = self.probe_until = 0
            self.control, self.routine = Lane(STOP_TX), Lane(can.REQUEST_ID)
        self.nonce = nonce
        if node == can.NODE and self.stage == 'open' and not self.routine.frames:
            self.probed = False
            self.probe_until = now + STALE_MS
            self.routine.queue(can.DISCOVERY_ID, [can.discovery(data, self.boot)], 0, now + SHORT_MS)

    def _health(self, now, uptime):
        sample = self.work.sample(now)
        busy = bool(sample.flags & (CAPTURE | WRITES))
        state = FAULT if sample.fault else BUSY if busy else IDLE
        flags = sample.flags | (PROFILE if self.verified_7w else 0)
        if self.poweroff is None:
            flags |= SIMULATED
        self.capable = not sample.fault and (flags & (STORAGE | WORKER)) == (STORAGE | WORKER)
        if self.capable:
            flags |= CAPABLE
        else:
            self.health_until = 0
        return HEALTH.pack(2, can.NODE, state, sample.profile, self.boot, uptime, flags,
                           sample.free_mib, sample.completed, sample.temp_dc, sample.fault)

    def feed(self, route, data, now):
        if route == can.QUERY_ID:
            self._probe(data, now)
            return
        if route not in (STOP_TX, can.REQUEST_ID):
            return
        lane = self.control if route == STOP_TX else self.routine
        p = lane.read(route, data, now)
        if p is None:
            return
        if (p.version != 1 or p.sender != p.origin or p.origin != self.origin or
                p.request <= self.last or self.stage != 'open' or lane.frames):
            self.dropped += 1
            return
        if route == STOP_TX:
            if (p.kind != STOP or p.payload != struct.pack('>I', self.boot) or
                    not self.identified or now >= self.health_until):
                self.dropped += 1
                return
            self.last = p.request
            self.work.close()  # Constant time. No worker or disk wait before acceptance.
            self.stage = 'accepting'
            self._progress(ACCEPT, lane.start + SHORT_MS)
            return
        if p.payload:
            return
        uptime = (now - self.start) & 0xffffffff
        if p.kind == can.HELLO and self.probed and now < self.probe_until:
            self.probed = self.identified = self.hello = False
            self.health_until = 0
            body = b''
        elif p.kind == can.IDENT and self.hello and not self.identified:
            body = self.identity + struct.pack('>II', self.boot, uptime)
        elif p.kind == can.STATUS and self.identified:
            body = self._health(now, uptime)
        else:
            self.dropped += 1
            return
        self.last = p.request
        response = can.Packet(p.kind + 1, self.boot, self.origin, p.request, body)
        lane.queue(can.REPLY_ID, can.fragments(response), response.kind, lane.start + SHORT_MS)

    def _progress(self, kind, deadline):
        if kind == can.ERROR:
            body = b'\x0b'
        else:
            flags = CLOSED | (SIM_REPLY if self.poweroff is None else 0)
            if kind == SAVED:
                flags |= DRAINED | SYNCED | OFF_NEXT
            body = PROGRESS.pack(1, flags, 0, self.boot)
        packet = can.Packet(kind, self.boot, self.origin, self.last, body)
        self.control.queue(STOP_RX, can.fragments(packet), kind, deadline)

    def confirm(self, route, data, now):
        lane = self.control if route == STOP_RX else self.routine
        kind = lane.confirm((route, data), now)
        if kind == 0:
            self.probed = True
        elif kind == can.HELLO_ACK:
            self.hello = True
        elif kind == can.IDENT_ACK:
            self.identified = True
        elif kind == can.STATUS_ACK and self.capable:
            self.health_until = now + STALE_MS
        elif kind == ACCEPT:
            self.deadline = now + self.final_ms
            self.stage = 'draining'
            self.drain = self.work.finish()
        elif kind == SAVED:
            self.stage = 'confirmed'
        elif kind == can.ERROR:
            self.stage = 'failed'

    def tick(self, now):
        """Call after draining both RX queues, including errors and local echoes."""
        self.control.check(now)
        self.routine.check(now)
        if self.stage in ('draining', 'confirmed') and now >= self.deadline:
            self.stage = 'failed'
            raise TimeoutError('D07 final observation deadline')
        if self.stage == 'draining' and self.drain.done():
            self.stage = 'reporting'
            try:
                self.drain.result()
            except Exception:
                self._progress(can.ERROR, self.deadline)
            else:
                self._progress(SAVED, self.deadline)
        if self.stage == 'confirmed':
            self.stage = 'simulated' if self.poweroff is None else 'poweroff_requested'
            if self.poweroff is not None:
                self.poweroff()  # One attempt, after the last confirmed A6 fragment.
        return self.control.take(now) or self.routine.take(now)
