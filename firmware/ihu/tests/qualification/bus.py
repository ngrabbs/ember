"""One deterministic CAN A arbitration per millisecond. Host tests only."""
from collections import Counter, deque
from concurrent.futures import Future
import ctypes as ct
from pathlib import Path
import subprocess

from firmware.eps.bench import BenchEPS
from firmware.ihu.engineering_a.provision import Assignment
from firmware.ihu.tests.test_eps_power import fixture
from firmware.payload import engineering_a as d07

HERE = Path(__file__).resolve().parent
EA = HERE.parents[1] / 'engineering_a'
FW = EA.parents[1]
PAIR = Assignment(42, 1, bytes(range(12)), bytes(range(12, 24)), 'A')
EPS, RADIO, PAYLOAD = 1, 2, 3  # D12 route indices, payload discovery node is 4
MONITOR, SAFE = 1, 2
STATS = ('ok tx rx bad drops missed timeout errors high reject dup peak_1s peak_100ms '
         'submitted_ms accepted_ms first_tx_ms state boot origin busy skip').split()


def build(directory, pair=PAIR, *, guarded=False):
    """Compile one host library per assignment. Each has one active bus."""
    lib = Path(directory) / f'pair-{pair.primary}-{pair.revision}-{int(guarded)}.so'
    power = ['-DD08_POWER_SIM', EA/'eps_power.c'] if guarded else []
    subprocess.run([
        'cc', '-std=c11', '-O2', '-Wall', '-Wextra', '-Werror', '-shared', '-fPIC',
        '-DIHU_ENGINEERING_A', *power, f'-DD09_REVISION={pair.revision}',
        f'-DD09_PRIMARY_B={int(pair.primary == "B")}', '-DFW_DIRTY=1',
        '-DFW_MAJOR=0', '-DFW_MINOR=41', '-DFW_PATCH=0', '-DFW_GIT="' + 'ab'*20 + '"',
        '-I', EA, '-I', FW/'comms_transport', '-I', FW/'transceiver',
        EA/'authority.c', EA/'traffic.c', EA/'eps_health.c',
        HERE.parent/'engineering_a_power.c', HERE/'peers.c', '-o', lib], check=True)
    c = ct.CDLL(str(lib))
    for name in ('sim_confirm', 'sim_receive', 'sim_ready', 'sim_bus_off',
                 'peers_receive', 'radio_confirm', 'radio_reset'):
        getattr(c, name).restype = None
    if guarded:
        c.sim_delay.restype = None
    return c


class Work:
    """Deterministic health and job completion. Tests can substitute jetson.Work."""
    def __init__(self):
        self.closed = False
        self.drain = Future()

    def sample(self, now):
        return d07.Sample(321, 450, flags=d07.WORKER | d07.STORAGE)

    def close(self):
        self.closed = True

    def finish(self):
        return self.drain


class Bus:
    def __init__(self, c, *, pair=PAIR, journals=None, record=True, monitor_connected=True):
        self.c, self.pair = c, pair
        self.monitor_connected = monitor_connected
        self.payload_failures = []
        self.journals = journals or {name: (ct.c_uint64 * 2048)(*([-1]*2048)) for name in 'AB'}
        self.now = 0
        self.out = ct.create_string_buffer(8)
        self.trace = [] if record else None
        self.counts = Counter()
        self.lost = Counter()
        self.drop = set()  # successful peer TX but absent at primary RX
        self.inject = deque()
        self.previous = self.payload = None
        self.payload_tx = {}
        self.eps = (fixture(pair.revision, 'AB'.index(pair.primary)+1)
                    if hasattr(c, 'sim_command') else BenchEPS())
        self.eps_tx = deque()
        self.eps_next = 0
        self.offline = False
        self.c.radio_reset(43)
        self.boot()

    def boot(self, *, primary_only=False):
        for name, uid in [('A', self.pair.a), ('B', self.pair.b)]:
            primary = name == self.pair.primary
            if primary_only and not primary:
                continue
            state = self.c.pair_boot(self.pair.record(name), uid, self.journals[name],
                                     primary, self.now)
            if state != (SAFE if primary else MONITOR):
                raise RuntimeError('D04 startup failed')
        self.offline = False

    def stats(self, route=EPS):
        data = (ct.c_uint32 * len(STATS))()
        if not self.c.sim_stats(route, data, len(STATS)):
            raise RuntimeError('host statistics layout mismatch')
        return dict(zip(STATS, data))

    def probe(self, node):
        if not self.c.sim_probe(node, self.now):
            raise RuntimeError(f'probe {node} refused at {self.now}')

    def start(self, *, power=False, work=None):
        self.probe(1)
        self.until(2760)
        self.probe(2)
        if power:
            self.until(4150)
            self.switch(1)
            self.until(4230)
            if not self.eps.commanded or not self.c.sim_record():
                raise RuntimeError('simulated ON failed')
        self.until(4770)
        self.start_payload(44, work)
        self.c.sim_ready(1)
        self.probe(4)
        self.until(8000)

    def start_payload(self, boot, work=None):
        if self.payload and (self.payload.stage != 'failed' or self.payload.boot == boot):
            raise RuntimeError('expected failed peer and new boot')
        self.work = work or Work()
        self.payload = d07.Peer(dict(git='ab'*20, dirty=1, version='0.8.0'), boot,
                                self.pair.revision, self.pair.primary, self.now, self.work)

    def switch(self, target):
        if type(self.eps) is BenchEPS:
            raise RuntimeError('read-only scenario')
        reason = self.c.sim_command(target, self.now, 1)
        if reason:
            raise RuntimeError(f'simulation release refused ({reason})')
        self.eps.supervise(self.c.sim_request(), target, self.now, mode='external')

    def _deliver(self, source, route, data):
        t, c = self.now, self.c
        if source == 'ihu':
            c.sim_confirm(t, 1)
        elif source == 'radio':
            c.radio_confirm(t, 1)
        elif source == 'payload':
            self.payload.confirm(route, data, t)
        if source != 'ihu' and route not in self.drop and not self.offline:
            c.sim_receive(route, data, len(data), t)
        c.peers_receive(route, data, len(data), t, self.monitor_connected)
        if source == 'ihu' or source == 'inject':
            self.eps_tx.extend(self.eps.feed(route, data, t))
            if self.payload and self.payload.stage not in ('simulated', 'failed'):
                try:
                    self.payload.feed(route, data, t)
                except RuntimeError as error:
                    # INT-12 injects a retired assignment. Only the Jetson
                    # process exits. Leave the bus running to observe expiry.
                    if (source != 'inject' or self.payload.stage != 'failed' or
                            str(error) != 'conflicting D04 assignment'):
                        raise
                    self.payload_tx.clear()
                    self.payload_failures.append((t, str(error)))

    def tick(self):
        t, c = self.now, self.c
        if self.previous:
            self._deliver(*self.previous)
            self.previous = None
        candidates = []
        if not self.offline:
            frame = c.sim_submit(t, self.out)
            if frame < 0:
                c.sim_bus_off()
                self.offline = True
            elif frame:
                candidates.append(('ihu', frame >> 8, self.out.raw[:frame & 255]))
        frame = c.radio_next(t, self.out)
        if frame:
            candidates.append(('radio', frame >> 8, self.out.raw[:frame & 255]))
        if self.eps_tx and t >= max(self.eps_next, self.eps_tx[0][0]):
            candidates.append(('eps', *self.eps_tx[0][1:]))
        if self.payload and self.payload.stage not in ('simulated', 'failed'):
            outgoing = self.payload.tick(t)
            if outgoing:
                self.payload_tx[outgoing[0]] = outgoing[1]
            if self.payload_tx:
                # The Jetson owns a control lane and a separate routine lane.
                route = min(self.payload_tx)
                candidates.append(('payload', route, self.payload_tx[route]))
        if self.inject and self.inject[0][0] <= t:
            candidates.append(('inject', *self.inject[0][1:]))
        if candidates:
            winner = min(candidates, key=lambda item: item[1])
            for source, route, data in candidates:
                if source != winner[0]:
                    self.lost[source] += 1
                    # IHU and Y24 are single-shot. The synthetic EPS stream
                    # and Linux TX queue retain their unsent frames.
                    if source == 'ihu':
                        c.sim_confirm(t, 0)
                    elif source == 'radio':
                        c.radio_confirm(t, 0)
            source, route, data = self.previous = winner
            if source == 'eps':
                self.eps_tx.popleft()
                self.eps_next = t + 2
            elif source == 'payload':
                del self.payload_tx[route]
            elif source == 'inject':
                self.inject.popleft()
            self.counts[route] += 1
            if self.trace is not None:
                owner = 'ihu_' + self.pair.primary.lower() if source == 'ihu' else source
                self.trace.append((t * 1000, route, data, owner))
        self.now += 1

    def until(self, end, *, steady=False):
        while self.now < end:
            self.tick()
            if (steady and not self.previous and not self.eps_tx and not self.payload_tx
                    and not self.inject and self.c.sim_idle()):
                # Fault-free soak only, aligned to the four D12 slot boundaries.
                self.now = min(end, ((self.now + 249) // 250) * 250)
