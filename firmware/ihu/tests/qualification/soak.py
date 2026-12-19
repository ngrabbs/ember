"""INT-13. Accelerated health polling, with no trace growth or device I/O."""
import argparse
import json
import platform
import subprocess
import tempfile

from .bus import Bus, build, EPS, RADIO, PAYLOAD


def endurance(c, seconds, *, fast=True):
    bus = Bus(c, record=False)
    bus.start()
    start = bus.now
    baseline = bus.counts.copy()
    routes = {'eps': EPS, 'radio': RADIO, 'payload': PAYLOAD}
    before = {name: bus.stats(r)['ok'] for name, r in routes.items()}
    bus.until(start + seconds * 1000, steady=fast)
    counts = bus.counts - baseline
    expected = {0x6a0: 7, 0x6a1: 30, 0x710: 7, 0x711: 14, 0x740: 6, 0x741: 13}
    faults = []
    if counts != {k: n * seconds for k, n in expected.items()}:
        faults.append('unexpected frame inventory')
    if bus.lost or bus.offline or not c.radio_live() or c.monitor_probe(bus.now):
        faults.append('arbitration, role or session')
    peers = {}
    for name, route in routes.items():
        data = bus.stats(route)
        data['polls'] = data['ok'] - before[name]
        peers[name] = data
        if (data['polls'] != seconds or not c.sim_fresh(route) or
                any(data[k] for k in ('bad', 'drops', 'missed', 'timeout', 'errors', 'reject', 'dup'))):
            faults.append(name)
    if bus.stats()['peak_1s'] > 185 or bus.stats()['peak_100ms'] > 74:
        faults.append('load')
    return dict(scenario='INT-13', evidence='simulation', hardware='unverified',
                simulated_seconds=seconds, frames=sum(counts.values()), peers=peers,
                failures=faults, steady_counts={f'{k:03x}': v for k, v in counts.items()})


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--seconds', type=int, default=60)
    args = parser.parse_args()
    if not 1 <= args.seconds <= 86400:
        parser.error('select 1 to 86400 simulated seconds')
    with tempfile.TemporaryDirectory() as tmp:
        result = endurance(build(tmp), args.seconds)
    result.update(git=subprocess.check_output(['git', 'rev-parse', 'HEAD'], text=True).strip(),
                  dirty=bool(subprocess.check_output(['git', 'status', '--porcelain'])),
                  python=platform.python_version(),
                  compiler=subprocess.check_output(['cc', '--version'], text=True).splitlines()[0])
    print(json.dumps(result, indent=2))
    return int(bool(result['failures']))


if __name__ == '__main__':
    raise SystemExit(main())
