"""Isolated Rev B model for D08. No bus adapter, GPIO or live switch mode."""
from dataclasses import dataclass, replace
import struct

from firmware.eps.bench import BenchEPS, SERVICE, RESPONSE_MS, PACING_MS, health
from firmware.payload.protocol import Packet
from ground.ember.codec import DICTIONARY, layout

SWITCH = DICTIONARY['can_services']['EPS_REV_B_SWITCH']
COMMAND = layout(SWITCH['request_fields'])
RESULT = layout(SWITCH['fields'])
REPORT = layout(SERVICE['fields'])
NAMES = [field['name'] for field in SERVICE['fields']]
# One tick to start the eight-fragment A3, seven inter-frame intervals.
REPLY_MS = 1 + 7 * PACING_MS


@dataclass(frozen=True)
class Conversion:
    """One source's last conversion, independent of the next register read."""
    sequence: int
    measured_at: int
    values: bytes
    valid: bool

    def after(self, previous):
        if previous is None:
            return self
        step = (self.sequence - previous.sequence) & 0xffff
        if 0 < step < 0x8000:
            return self
        # Keep the high-water mark. Only an advancing sample can repair
        # a regression, conflicting repeat or apparently younger conversion.
        if (step or not previous.valid or self.values != previous.values or
                self.measured_at > previous.measured_at):
            return replace(previous, valid=False)
        return self


PACK_STATUS = ('battery_status', 'safety_status', 'pf_status', 'operation_status')
ALERTS = ('raw_limit_alerts', 'raw_charger_state_alerts', 'raw_charge_status_alerts')


def blocking_fault(v):
    return (v['levels'] & 7 != 7 or
            (v['pack_quality'] == 1 and not v['discharge_allowed']) or
            any(v[k] for k in PACK_STATUS + ALERTS))


class GuardedEPS(BenchEPS):
    """One synthetic board boot, fixed D04 assignment. Start inhibited.

    The fixture must provide independent local evidence. A CAN frame cannot
    manufacture clearance, qualify limits or supply a shutdown observation.
    """
    def __init__(self, boot, revision, primary):
        super().__init__(boot)
        if not 1 <= revision <= 0xffffe or primary not in ('A', 'B'):
            raise ValueError('D04 assignment')
        self.prefix = revision << 12 | (primary == 'B') << 11
        self.nonce = self.probe_until = self.reports = self.last_health = 0
        self.commanded = self.changes = self.last_result = 0
        self.cached = self.release = self.saved = None
        self.cycle = 0
        self.cleared = False
        self.awaiting_identity = False
        self._mode = self.report_mode = None
        self.pack = self.adc = None
        self.bus_off = None
        self.inputs = {}
        self.limits = {}
        self.cut_delay_ms = None

    @property
    def mode(self):
        return self._mode

    @mode.setter
    def mode(self, source):
        # Even a brief transition invalidates the last ON source evidence.
        if self._mode != source:
            self.report_mode = None
        self._mode = source

    def interrupt(self):
        """Inject local protection or operator removal. No remote equivalent."""
        self.cleared = False
        self.commanded = self.cycle = self.reports = 0
        self.release = self.saved = None

    def local_clear(self, *, reviewed):
        if reviewed and not self.commanded:
            self.cleared = True

    def supervise(self, request, target, now, *, mode=None):
        # Snapshot the supervisor's source decision outside the wire format.
        source = self.mode if mode is None else mode
        self.release = (self.origin, request, target, self.sequence, now, source)

    def observe_saved(self, cycle, stop, now):
        # Independent test harness observation of a validated simulated A6.
        if self.commanded and cycle and cycle == self.cycle and stop > cycle and self.saved is None:
            self.saved = (stop, now)

    def feed(self, can_id, data, now):
        if can_id == 0x700:
            self.reader.expire(now / 1000)
            if len(data) != 8:
                return []
            version, node, nonce, sender = struct.unpack('>BBHI', data)
            if (version != 1 or node != 1 or not nonce or sender & ~0x7ff != self.prefix or
                    sender & 0x7ff >= 2043 or sender < (self.origin or 0) or
                    (sender == self.origin and nonce <= self.nonce)):
                return []
            busy = now < self.free_at or self.reader.active
            if sender == self.origin and busy:
                return []
            if sender != self.origin:
                # Revoke the old boot even when we cannot schedule an ACK.
                # BenchEPS also discards its reader and session on boot change.
                self.cached = self.release = self.saved = None
                self.awaiting_identity = False
                self.cycle = self.reports = 0
                if self.origin:
                    self.cleared = False
            self.nonce = nonce
            self.probe_until = 0 if busy else now + 3000
            reply = super().feed(can_id, data, now)
            return [] if busy else reply
        return super().feed(can_id, data, now)

    def _sample(self, now, seq):
        values = dict(self.inputs)
        levels = values.pop('levels', 0xf7) & ~8
        if self.mode == 'battery_idle':
            values = dict({'charger_quality': 0, 'raw_telemetry_status': 0,
                           'charger_age_ms': 65535}, **values)
        return health(seq, now, levels=levels | self.commanded << 3,
                      last_result=self.last_result, **values)

    def _conversions(self, body, v, now):
        # A1 offsets 30..55 are one U7 sample. Only 78..91 are U6 ADC
        # values. New U6 status reads cannot refresh a sleeping converter.
        pack = Conversion(v['pack_sequence'], now - v['pack_age_ms'],
                          body[7:8] + body[30:56],
                          v['pack_quality'] == 1 and v['levels'] & 0xd4 == 0xd4 and
                          v['pack_read_ms'] <= v['pack_age_ms'] < 3000).after(self.pack)
        if self.mode == 'battery_idle' and not v['charger_quality'] and not v['raw_telemetry_status']:
            return pack, self.adc
        adc = Conversion(v['charger_sequence'], now - v['charger_age_ms'], body[78:92],
                         v['charger_quality'] == 1 and bool(v['levels'] & 32) and
                         v['raw_telemetry_status'] == 1 and
                         v['charger_read_ms'] <= v['charger_age_ms'] < 6500).after(self.adc)
        return pack, adc

    def _decision(self, p, target, seq, now):
        if not self.identified or self.reports < 2 or seq != self.sequence or now - self.last_health >= 3000:
            return 'SESSION'
        if not self.release:
            return 'OPERATOR'
        origin, request, action, sample, issued, source = self.release
        if ((origin, request, action, sample) != (p.origin, p.request, target, seq) or
                not 0 <= now - issued < RESPONSE_MS - REPLY_MS):
            return 'OPERATOR'
        if target == self.commanded:
            return 'STATE'
        body = self._sample(now, seq)
        v = dict(zip(NAMES, REPORT.unpack(body)))
        if (v['controller_can'] != 4 or v['controller_age_ms'] >= 3000 or
                v['bus_off'] != self.bus_off):
            return 'SESSION'
        if not self.cleared or v['levels'] & 7 != 7:
            return 'FAULT'
        if not target:
            if blocking_fault(v):
                return 'FAULT'
            if (not self.cycle or not self.saved or not self.cut_delay_ms or self.cut_delay_ms < 0 or
                    p.request <= self.saved[0] or now - self.saved[1] < self.cut_delay_ms):
                return 'SHUTDOWN'
            return 'OK'
        if (v['levels'] & 0xd0 != 0xd0 or v['pack_quality'] != 1 or v['discharge_allowed'] != 1 or
                not v['pack_read_ms'] <= v['pack_age_ms'] < 3000 or
                any(v[k] for k in PACK_STATUS)):
            return 'PACK'
        if (not v['levels'] & 32 or v['raw_chem_cells'] != 0x0302 or
                v['charger_read_ms'] >= 6500 or v['charger_read_ms'] > v['charger_age_ms'] or
                any(v[k] for k in NAMES[NAMES.index('raw_config_bits'):NAMES.index('raw_vbat')])):
            return 'CHARGER'
        required = ['pack_mv', 'group1_mv', 'group2_mv', 'net_ma', 'ts1_dC', 'ts2_dC']
        if self.mode == 'battery_idle':
            if v['charger_quality'] or v['raw_telemetry_status']:
                return 'CHARGER'
        elif self.mode == 'external':
            if v['charger_quality'] != 1 or v['charger_age_ms'] >= 6500 or v['raw_telemetry_status'] != 1:
                return 'CHARGER'
            required += ['raw_vbat', 'raw_vin', 'raw_vout', 'raw_ibat', 'raw_iin', 'raw_die_temp']
        else:
            return 'CHARGER'
        if source != self.mode or self.report_mode != self.mode:
            return 'OPERATOR'
        for name in required:
            low, high = self.limits.get(name, (0, 0))
            value = v[name]
            if name in ('raw_ibat', 'raw_iin') and value >= 32768:
                value -= 65536
            if low >= high or not low <= value <= high:
                return 'LIMITS'
        pack, adc = self._conversions(body, v, now)
        if not pack.valid:
            return 'PACK'
        if self.mode == 'external' and not adc.valid:
            return 'CHARGER'
        return 'OK'

    def _response(self, p, now):
        if p.version != 1 or p.sender != p.origin or p.origin != self.origin:
            return None
        if self.cached and p.request == self.cached[0].request:
            return self.cached[1] if p == self.cached[0] else None
        if self.last and p.request <= self.last.request:
            return self.reply if p == self.last else None
        if p.kind == 1 and now >= self.probe_until:
            return None
        if p.kind == 0x18 and not self.awaiting_identity:
            return None
        if p.kind == 0xa2:
            if len(p.payload) != COMMAND.size:
                return None
            version, target, boot, seq = COMMAND.unpack(p.payload)
            if version != SWITCH['version'] or target > 1 or boot != self.boot:
                return None
            reason = SWITCH['reasons'][self._decision(p, target, seq, now)]
            body = RESULT.pack(version, 2 if reason else 1, reason,
                               self.commanded if reason else target, target, seq, 0)
            return Packet(0xa3, self.boot, p.origin, p.request, body)
        reply = super()._response(p, now)
        if reply and reply.kind == 0xa1:
            body = self._sample(now, (self.sequence + 1) & 0xffff)
            return Packet(0xa1, self.boot, p.origin, p.request, body)
        return reply

    def _commit(self, p, reply, now):
        if (self.cached and p == self.cached[0]) or p == self.last:
            return
        super()._commit(p, reply, now)
        if reply.kind == 2:
            self.awaiting_identity = True
            self.reports = self.probe_until = self.cycle = 0
            self.cached = self.release = self.saved = None
        elif reply.kind == 0x19:
            self.awaiting_identity = False
        elif reply.kind == 0xa1:
            v = dict(zip(NAMES, REPORT.unpack(reply.payload)))
            self.pack, self.adc = self._conversions(reply.payload, v, now)
            active = v['controller_can'] == 4 and v['controller_age_ms'] < 3000
            if not active or now - self.last_health >= 3000:
                self.reports = 0
            if not self.reports or v['bus_off'] != self.bus_off or blocking_fault(v):
                self.cycle = 0
                self.saved = None
            self.bus_off = v['bus_off']
            self.report_mode = self.mode
            self.reports += int(active)
            self.last_health = now
        elif reply.kind == 0xa3:
            # Retain local recheck evidence only for committed transactions.
            body = self._sample(now, self.sequence)
            self.pack, self.adc = self._conversions(body, dict(zip(NAMES, REPORT.unpack(body))), now)
            self.cached = (p, reply)
            self.release = self.saved = None
            self.last_result = reply.payload[1]
            self.cycle = 0
            if self.last_result == 1:
                self.commanded = reply.payload[3]
                self.changes += 1
                self.cycle = p.request if self.commanded else 0
