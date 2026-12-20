"""Read normalized CAN A SOF captures and primary UART snapshots. No device I/O."""
import argparse
from collections import Counter, deque
import csv
import json
from pathlib import Path
import struct
import subprocess

from firmware.payload.protocol import Packet, Reassembler, fragments
from .health import EPSReports, validators

NODES = {1: 'eps', 2: 'radio', 4: 'payload'}
ROUTES = {0x690: 4, 0x6a0: 1, 0x710: 2, 0x740: 4}
# Request type, reply type, request bytes, reply bytes. No A2/A3 or RF commands.
POLL = {1: (0xa0, 0xa1, 4, 96), 2: (0xa8, 0xa9, 4, 32), 4: (0x94, 0x95, 0, 28)}
HEADER = ['time_us', 'can_id', 'data', 'source']
FINAL_US = 15_000_000  # Default D07 simulation observation budget, never a cut delay.
LEASE_US = 3_000_000


def read_csv(stream):
    rows = csv.reader(stream)
    if next(rows, None) != HEADER:
        raise ValueError('expected ' + ','.join(HEADER))
    for number, row in enumerate(rows, 2):
        try:
            time, can_id, data, source = row
            route = -1 if can_id == 'ERROR' else int(can_id, 16)
            if route < 0 and can_id != 'ERROR':
                raise ValueError()
            yield int(time), route, bytes.fromhex(data), source
        except ValueError as exc:
            raise ValueError(f'bad capture row {number}') from exc


class Window:
    def __init__(self, length):
        self.length = length
        self.starts = deque()
        self.peak = 0

    def add(self, now):
        while self.starts and now - self.starts[0] >= self.length:
            self.starts.popleft()
        self.starts.append(now)
        self.peak = max(self.peak, len(self.starts))

    def summary(self):
        return dict(frames=self.peak, budget_percent=round(self.peak * 27000 / self.length, 3))


class Trace:
    def __init__(self, boot):
        if not 1 <= boot >> 12 <= 0xffffe or boot & 0x7ff >= 2043:
            raise ValueError('expected commissioned D04 primary boot ID')
        self.boot = boot
        self.primary = 'ihu_b' if boot & 0x800 else 'ihu_a'
        self.routine, self.burst = Window(1000000), Window(100000)
        self.ids, self.issues, self.completed = Counter(), Counter(), Counter()
        self.examples = []
        self.readers, self.first, self.previous = {}, {}, {}
        self.pending, self.peers, self.phase, self.last_request = {}, {}, {}, {}
        self.probe = self.last_probe = None
        self.now = -1
        self.unknown = 0
        self.spans, self.stops = {}, {}
        self.changes = []
        self.hello_permits = {}
        self.radio_renewed = self.uptime = self.eps = None
        self.interrupted = []
        self.samples = {}
        self.capable_at = self.stop_basis = None
        self.polls = {}

    def flag(self, problem):
        self.issues[problem] += 1
        if len(self.examples) < 20:
            self.examples.append(dict(time_us=self.now, issue=problem))

    def frame(self, time, route, data, source):
        if time < 0 or time < self.now:
            raise ValueError('expected monotonic nonnegative SOF timestamps')
        self.now = time
        self.burst.add(time)
        if route not in (0x690, 0x691):
            self.routine.add(time)
        if route == -1:
            return self.flag('bus_error')
        if not 0 <= route <= 0x7ff or len(data) > 8:
            return self.flag('not_classical_standard')
        self.ids[f'{route:03x}'] += 1
        base = route & ~1
        discover = route in (0x700, 0x701, 0x702, 0x704)
        if discover:
            owner = self.primary if route == 0x700 else NODES[route - 0x700]
        elif base in ROUTES:
            owner = self.primary if route == base else NODES[ROUTES[base]]
        else:
            return self.flag('forbidden_id')
        if source == '?':
            self.unknown += 1
        elif source != owner:
            self.flag('unexpected_transmitter')
        if discover:
            return self.discovery(route, data)
        if route not in self.readers:
            self.readers[route] = Reassembler(route)
        reader = self.readers[route]
        if reader.active and time - self.previous[route] < 2000:
            self.flag('fragment_pacing')
        self.previous[route] = time
        if data and data[0] & 1:
            self.first[route] = time
            if route == 0x690:
                # A 95 can finish during A4. Only earlier health can authorize it.
                self.stop_basis = self.capable_at
        errors, timeouts = reader.errors, reader.timeouts
        packet = reader.feed(route, data, time / 1e6)
        if reader.timeouts != timeouts:
            self.flag('fragment_timeout')
        if reader.errors != errors:
            self.flag('malformed_or_out_of_order')
        if packet:
            self.packet(base, route, packet)

    def discovery(self, route, data):
        if len(data) != 8:
            return self.flag('bad_discovery')
        version, node, nonce, boot = struct.unpack('>BBHI', data)
        if version != 1 or node not in NODES or not nonce or not boot:
            return self.flag('bad_discovery')
        if route == 0x700:
            if boot != self.boot:
                return self.flag('primary_boot_change')
            if self.probe:
                self.flag('missing_discovery_reply')
            if self.last_probe:
                previous, last_nonce = self.last_probe
                if self.now - previous < 2000000 or nonce <= last_nonce:
                    self.flag('probe_spacing_or_replay')
            self.last_probe = self.now, nonce
            self.probe = node, nonce, self.now
            return
        if (route != 0x700 + node or not self.probe or self.probe[:2] != (node, nonce)
                or self.now - self.probe[2] >= 1000000):
            return self.flag('unmatched_discovery')
        self.probe = None
        if node == 4 and boot >> 31:
            self.flag('live_payload_peer')
        self.hello_permits[node] = self.last_probe[0]
        if self.peers.get(node) != boot:
            if node in self.peers:
                self.flag('peer_boot_change')
            self.changes.append(dict(time_us=self.now, node=node, boot=boot))
            self.peers[node] = boot
            self.phase[node] = 'probed'
            if node == 1:
                self.eps = EPSReports()
            elif node == 4:
                self.capable_at = self.uptime = None

    def interrupt_poll(self, stop, start):
        """Recognize only an exact partial status query at a STOP boundary."""
        reader = self.readers.get(0x740)
        if (not reader or not reader.active or
                not 0 < start - self.previous[0x740] <= start - self.first[0x740] < 250000):
            return
        # D12 can preempt a partially sent 94. The next full request is A4.
        if stop.request - 1 <= self.last_request.get(4, 0) or reader.token != ((stop.request - 1) & 0xffff):
            return
        query = Packet(0x94, self.boot, self.boot, stop.request - 1)
        if reader.next < len(list(fragments(query))) and query.encode().startswith(reader.used):
            self.interrupted.append(dict(request=query.request, stop=stop.request, at_us=start))
            self.readers[0x740] = Reassembler(0x740)

    def packet(self, base, route, p):
        node = ROUTES[base]
        peer = self.peers.get(node)
        if p.kind in (0xa2, 0xa3):
            return self.flag('forbidden_eps_switch')
        if p.version != 1 or p.origin != self.boot or p.sender != (self.boot if route == base else peer):
            return self.flag('wrong_boot_or_version')
        if peer is None:
            return self.flag('no_discovery')
        if route == base:
            start = self.first[route]
            request = (p.kind, len(p.payload))
            if base == 0x690:
                if peer >> 31 or (p.payload and p.payload[0] & 128):
                    self.flag('live_stop')
                expected, size = 0xa5, 8
                if (request != (0xa4, 4) or self.phase[node] != 'live' or
                        self.stop_basis is None or not 0 < start - self.stop_basis < LEASE_US):
                    return self.flag('invalid_stop')
            elif request == (1, 0):
                probe = self.hello_permits.get(node)
                if probe is None or (node in (2, 4) and self.now - probe >= LEASE_US):
                    return self.flag('hello_without_probe')
                expected, size = 2, 0
            elif request == (0x18, 0) and self.phase[node] == 'hello':
                expected, size = 0x19, 32
            else:
                kind, expected, length, size = POLL[node]
                if request != (kind, length) or self.phase[node] not in ('identified', 'live'):
                    return self.flag('forbidden_request_or_phase')
            if p.payload and int.from_bytes(p.payload, 'big') != peer:
                return self.flag('wrong_target_boot')
            # Node 4 has two independent lanes, but one replay high-water mark.
            if p.request <= self.last_request.get(node, 0):
                return self.flag('duplicate_or_old_request')
            if base in self.pending:
                self.flag('missing_reply')
            if base == 0x690:
                self.interrupt_poll(p, start)
            self.last_request[node] = p.request
            self.pending[base] = (p.request, peer, expected, size, start, self.now)
            if base == 0x690:
                self.stops[p.request] = dict(peer=peer, start_us=start)
                self.capable_at = None
            elif expected == 2:
                if node == 2:
                    self.radio_renewed = probe
                if node == 4:
                    self.capable_at = None
                del self.hello_permits[node]
                self.phase[node] = 'awaiting_hello'
            elif expected == POLL[node][1]:
                poll = self.polls.setdefault(NODES[node], dict(count=0, max_gap_us=0))
                start = self.first[route]
                if poll['count']:
                    poll['max_gap_us'] = max(poll['max_gap_us'], start - poll['last_us'])
                poll['count'] += 1
                poll['last_us'] = start
            return

        match = self.pending.get(base)
        if not match or match[:2] != (p.request, p.sender):
            return self.flag('duplicate_or_unmatched_reply')
        _, _, expected, size, start, boundary = match
        if self.first[route] <= boundary:
            return self.flag('premature_reply')
        if p.kind == 0x7f:
            del self.pending[base]
            return self.flag('rejected_request')
        if p.kind != expected or len(p.payload) != size:
            return self.flag('reply_order_or_size')
        data = p.payload
        if expected == 0x19 and (data[3] > 1 or int.from_bytes(data[24:28], 'big') != peer):
            return self.flag('bad_identity')
        if node == 2:
            if self.radio_renewed is None or self.now - self.radio_renewed >= LEASE_US:
                self.phase[node] = 'expired'
                return self.flag('radio_lease_expired')
            if expected == 0xa9:
                mode = 0 if self.phase[node] == 'identified' else 1
                if not validators().check_radio(data, len(data)) or data[2] != mode:
                    return self.flag('radio_status_or_inhibit')
            self.radio_renewed = start
        if expected == 0xa1:
            if not self.eps.observe(data, self.phase[node] == 'identified', start, self.now, self.flag):
                return
        if expected == 0x95:
            self.capable_at = None
            capable = validators().check_payload(data, len(data), peer)
            if capable < 0:
                return self.flag('bad_payload_status')
            uptime = int.from_bytes(data[8:12], 'big')
            if self.uptime is not None and not 0 < (uptime - self.uptime) % 2**32 < 2**31:
                return self.flag('payload_uptime')
            self.uptime = uptime
            if capable:
                self.capable_at = self.now
        if base == 0x690:
            flags = (1 if expected == 0xa5 else 15) | (0 if peer >> 31 else 128)
            if data != struct.pack('>BBHI', 1, flags, 0, peer):
                return self.flag('bad_stop_evidence')
            stop = self.stops[p.request]
            stop['a5_us' if expected == 0xa5 else 'a6_us'] = self.now
            if expected == 0xa6 and self.now - boundary >= FINAL_US:
                stop['final_timing'] = 'late'
                self.flag('final_wire_late')
        if expected != 0xa6:
            span = self.now - start
            key = f'{base:03x}'
            self.spans[key] = max(span, self.spans.get(key, 0))
            if span >= 250000:
                self.flag('short_exchange_late')
                if node == 4:
                    self.capable_at = None
                return
        if expected == 0xa5:
            self.pending[base] = (p.request, peer, 0xa6, 8, start, self.now)
            return
        del self.pending[base]
        if expected == POLL[node][1] and not (node == 1 and self.eps.last['baseline']):
            self.samples[NODES[node], p.request] = peer, start, self.now
        if expected == 0xa6 and stop.get('final_timing') == 'late':
            return
        self.completed[f'{base:03x}'] += 1
        if base != 0x690:
            self.phase[node] = {2: 'hello', 0x19: 'identified'}.get(expected, 'live')

    def finish(self):
        if not self.ids:
            self.flag('empty_trace')
        if self.probe:
            self.flag('missing_discovery_reply')
        for reader in self.readers.values():
            if reader.active:
                self.flag('incomplete_packet')
        for _, _, kind, _, _, _ in self.pending.values():
            self.flag('missing_final' if kind == 0xa6 else 'missing_reply')
        if self.routine.peak > 185 or self.burst.peak > 74:
            self.flag('load_review')
        return dict(frames_by_id=self.ids, unattributed_frames=self.unknown,
                    routine_1s=self.routine.summary(), total_100ms=self.burst.summary(),
                    peer_boots=self.changes, completed=self.completed, health_polls=self.polls,
                    interrupted_polls=self.interrupted, eps_last=self.eps.last if self.eps else {},
                    max_first_to_last_sof_us=self.spans, stops=self.stops,
                    findings=self.issues, examples=self.examples)


def read_releases(stream, primary):
    """Optional independently recorded D12 releases in primary TIM2 ticks."""
    rows = csv.reader(stream)
    if next(rows, None) != ['primary_boot', 'peer_boot', 'route', 'request', 'release_ms']:
        raise ValueError('invalid D12 release log header')
    releases = {}
    for row in rows:
        origin, peer, name, request, stamp = row
        key = name, int(request)
        if (int(origin) != primary or name not in NODES.values() or key in releases or
                not 0 < int(peer) <= 0xffffffff or not 0 < key[1] <= 0xffffffff or
                not 0 <= int(stamp) <= 0xffffffff):
            raise ValueError('invalid or duplicate D12 release')
        releases[key] = int(peer), int(stamp)
    return releases


def health_timing(trace, releases, stamps, offset, uncertainty):
    counts = {name: Counter() for name in NODES.values()}
    for key in releases.keys() - trace.samples.keys():
        trace.flag('unmatched_release')
    for key, (peer, start, end) in trace.samples.items():
        result = 'unverified'
        stamp = stamps.get(key)
        if key in releases:
            actual, release = releases[key]
            if actual != peer:
                trace.flag('release_boot_mismatch')
            elif offset is not None and start < release * 1000 + offset - uncertainty:
                trace.flag('release_after_sof')
            elif stamp is not None:
                if ((stamp - release) & 0xffffffff) >= 250:
                    result = 'late'
                    trace.flag('health_deadline')
                else:
                    result = 'within_bound'
        counts[key[0]][result] += 1
    return counts


def uart(lines, trace, offset, uncertainty, releases):
    """Join retained D07 outcomes using the current D04 boot and full request."""
    lows, counters, events, stamps, load = [], {}, {}, {}, {}
    conflicts = set()
    matched = False
    snapshots = 0
    for number, line in enumerate(lines, 1):
        words = line.split()
        if not words or words[0] not in ('D04', 'D07', 'D08', 'D09', 'D12'):
            continue
        fields = dict(word.split('=', 1) for word in words if '=' in word)
        try:
            if words[0] == 'D04':
                snapshots += 1
                position = 2 if trace.primary == 'ihu_b' else 1
                matched = (int(fields['boot']) == trace.boot and int(fields['primary']) ==
                           int(fields['node']) == position and fields['state'] == 'SAFE' and
                           int(fields['revision']) == trace.boot >> 12 and fields['fault'] == 'none')
                if not matched:
                    trace.flag('uart_primary_state')
                if int(fields['uart_losses']):
                    trace.flag('uart_loss')
                if fields['stack_free_words'] != 'unavailable':
                    can, console = map(int, fields['stack_free_words'].split('/'))
                    lows = [min(x, y) for x, y in zip(lows or [can, console], [can, console])]
            elif words[0] == 'D12' and 'queued' in fields:
                routine, burst = map(int, fields['excess'].split('/'))
                for key, value in [('peak_1s', int(fields['peak_1s'])),
                                   ('peak_100ms', int(fields['peak_100ms'])),
                                   ('routine_excess', routine), ('burst_excess', burst)]:
                    load[key] = max(load.get(key, 0), value)
                if routine or burst or load['peak_1s'] > 185 or load['peak_100ms'] > 74:
                    trace.flag('uart_load_review')
            elif words[0] == 'D12' and words[1] in ('stop', 'eps', 'radio', 'payload', 'discovery', 'other'):
                peak = counters.setdefault(words[1], {})
                for key in ('high', 'drops', 'bad', 'dup', 'busy', 'skip', 'timeout', 'missed',
                            'errors', 'reject'):
                    peak[key] = max(peak.get(key, 0), int(fields[key]))
                if words[1] in NODES.values() and 'sample' in fields:
                    key = words[1], int(fields['sample'])
                    fresh, peer, stamp = (int(fields[k]) for k in ('fresh', 'boot', 'at_ms'))
                    if fresh not in (0, 1) or not 0 <= stamp <= 0xffffffff:
                        raise ValueError('invalid sample fields')
                    if not fresh:
                        if key[1]:
                            trace.flag('uart_historical_sample')
                        continue
                    sample = trace.samples.get(key)
                    if (not matched or not sample or sample[0] != peer or
                            (key in stamps and stamps[key] != stamp) or
                            (offset is not None and sample[2] > stamp * 1000 + offset + uncertainty)):
                        trace.flag('uart_sample_disagreement')
                        stamps[key] = None
                    else:
                        stamps[key] = stamp
            elif words[0] == 'D08' and fields.get('PB15_cmd') == '1':
                trace.flag('uart_command_high')
            elif words[0] == 'D08' and 'switch' in fields:
                if fields['switch'] != 'inhibited' or fields['physical'] != 'read_only':
                    trace.flag('uart_eps_inhibit')
            elif words[0] == 'D09' and fields.get('live') == '1':
                if fields['tx_inhibited'] != '1' or fields['rf_queue'] != '0' or fields['fault'] != '0':
                    trace.flag('uart_radio_inhibit')
            elif words[0] == 'D07' and 'boot' in fields:
                if int(fields['boot']) >> 31:
                    trace.flag('uart_live_payload_peer')
            elif words[0] == 'D07' and fields.get('live') == '1' and fields.get('layout') == '2':
                if fields['simulated'] != '1':
                    trace.flag('uart_live_payload_health')
            elif words[0] == 'D07' and 'stop' in fields:
                if fields['cut'] != 'disabled' or fields['shutdown'] != 'unconfirmed':
                    trace.flag('uart_cut_inhibit')
                if fields['live_build'] != '0':
                    trace.flag('uart_live_build')
                if fields['stop'] == 'idle':
                    continue
                if fields['simulated'] != '1':
                    trace.flag('uart_live_stop')
                    if fields['live_build'] == '0':
                        trace.flag('uart_build_disagreement')
                request = int(fields['request'])
                stop = trace.stops.get(request)
                if not matched or not stop or stop['peer'] != int(fields['peer']):
                    trace.flag('uart_unmatched_stop')
                    continue
                state = fields['stop']
                if state not in ('requested', 'accepted', 'saved_reported', 'rejected', 'unknown'):
                    raise ValueError('invalid stop state')
                if state in ('rejected', 'unknown'):
                    trace.flag('uart_stop_failure')
                values = tuple(int(fields[k]) for k in ('submitted_ms', 'accepted_ms', 'final_ms',
                                                       'observe_ms', 'simulated'))
                if (not all(0 <= v <= 0xffffffff for v in values[:3]) or
                        not 0 < values[3] <= 60000 or values[4] not in (0, 1)):
                    raise ValueError('invalid STOP fields')
                if fields['live_build'] != '0' or values[3] * 1000 != FINAL_US:
                    trace.flag('uart_stop_profile')
                    conflicts.add(request)
                if request in events:
                    old_state, old = events[request]
                    if (old[0] != values[0] or old[3:] != values[3:] or
                            (old_state == 'accepted' and old[1] != values[1]) or
                            (old_state in ('unknown', 'saved_reported', 'rejected') and
                             (old_state, old) != (state, values))):
                        trace.flag('uart_conflicting_stop')
                        conflicts.add(request)
                events[request] = state, values
        except (IndexError, KeyError, ValueError) as exc:
            raise ValueError(f'incomplete UART record on line {number}') from exc
    for name, peak in counters.items():
        for key in ('drops', 'bad', 'dup', 'timeout', 'missed', 'errors', 'reject'):
            if peak[key]:
                trace.flag(f'uart_{name}_{key}')
    for request, stop in trace.stops.items():
        stop['shutdown'] = 'unconfirmed'
        stop['sof_10ms'] = 'unverified'
        stop['accept_timing'] = 'unverified'
        stop.setdefault('final_timing', 'unverified')
        if request not in events or request in conflicts:
            continue
        state, values = events[request]
        submitted, accepted, final, budget, simulated = values
        stop['uart_outcome'] = state
        has_final = state == 'saved_reported'
        has_accept = has_final or state == 'accepted' or accepted != 0
        if ((has_accept and 'a5_us' not in stop) or (has_final and 'a6_us' not in stop) or
                simulated != int(not (stop['peer'] >> 31))):
            trace.flag('uart_stop_disagreement')
            continue
        if has_accept:
            stop['accept_ms'] = (accepted - submitted) & 0xffffffff
            stop['accept_timing'] = 'late' if stop['accept_ms'] >= 250 else 'within_bound'
        if has_final:
            stop['drain_ms'] = (final - accepted) & 0xffffffff
            if stop['final_timing'] != 'late':
                stop['final_timing'] = 'late' if stop['drain_ms'] >= budget else 'within_bound'
        if stop.get('accept_ms', 0) >= 250 or stop.get('drain_ms', 0) >= budget:
            trace.flag('uart_stop_deadline')
        if offset is None:
            continue
        delta = stop['start_us'] - (submitted * 1000 + offset)
        stop['submit_to_sof_us'] = delta
        if (delta + uncertainty < 0 or
                (has_accept and stop['a5_us'] > accepted * 1000 + offset + uncertainty) or
                (has_final and stop['a6_us'] > final * 1000 + offset + uncertainty)):
            trace.flag('clock_or_event_mismatch')
            for key in ('accept_timing', 'final_timing'):
                if stop[key] == 'within_bound':
                    stop[key] = 'unverified'
        elif delta - uncertainty > 10000:
            stop['sof_10ms'] = 'late'
            trace.flag('stop_sof_late')
        elif delta + uncertainty <= 10000:
            stop['sof_10ms'] = 'within_bound'
    return dict(snapshots=snapshots, min_stack_free_words_can_console=lows,
                load_maxima=load, health_timing=health_timing(trace, releases, stamps, offset, uncertainty),
                route_counter_maxima=counters, offset_us=offset, uncertainty_us=uncertainty)


def analyze(frames, boot, lines=(), *, offset=None, uncertainty=None, releases=None):
    if (offset is None) != (uncertainty is None) or (uncertainty is not None and uncertainty < 0):
        raise ValueError('supply both offset and nonnegative uncertainty or neither')
    trace = Trace(boot)
    for frame in frames:
        trace.frame(*frame)
    summary = uart(lines, trace, offset, uncertainty, releases or {})
    result = trace.finish()
    result['uart'] = summary
    result['primary_boot'] = boot
    result['hardware_qualification'] = 'requires independent review'
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('capture', type=Path)
    parser.add_argument('--boot', type=lambda s: int(s, 0), required=True)
    parser.add_argument('--uart', type=Path)
    parser.add_argument('--releases', type=Path)
    parser.add_argument('--offset-us', type=int)
    parser.add_argument('--uncertainty-us', type=int)
    args = parser.parse_args()
    try:
        releases = {}
        if args.releases:
            if not args.uart:
                parser.error('release correlation requires --uart')
            with args.releases.open(newline='') as log:
                releases = read_releases(log, args.boot)
        with args.capture.open(newline='') as stream:
            if args.uart:
                with args.uart.open() as log:
                    report = analyze(read_csv(stream), args.boot, log, offset=args.offset_us,
                                     uncertainty=args.uncertainty_us, releases=releases)
            else:
                if args.offset_us is not None or args.uncertainty_us is not None:
                    parser.error('alignment requires --uart')
                report = analyze(read_csv(stream), args.boot)
    except (OSError, csv.Error, ValueError, subprocess.CalledProcessError) as exc:
        parser.error(str(exc))
    print(json.dumps(report, indent=2))
    return int(bool(report['findings']))


if __name__ == '__main__':
    raise SystemExit(main())
