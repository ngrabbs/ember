"""Generate a short synthetic read-only capture with a STOP during an EPS reply."""
import argparse
import csv
from pathlib import Path
import tempfile

from .bus import Bus, build
from .trace import HEADER


def capture(c, destination):
    b = Bus(c)
    b.start()
    b.until(8020)
    if not c.sim_stop(b.now):
        raise RuntimeError('STOP not admitted')
    b.until(8150)
    b.work.drain.set_result(None)
    b.until(8900)
    if b.payload.stage != 'simulated' or not c.sim_saved_at():
        raise RuntimeError('no matching simulated A6')
    with (destination/'simulated.csv').open('x', newline='') as stream:
        writer = csv.writer(stream)
        writer.writerow(HEADER)
        for t, route, data, source in b.trace:
            writer.writerow([t, f'{route:03x}', data.hex(), source])
    # Match UART field names for the parser. No target stack measurement.
    event = b.stats(0)
    with (destination/'simulated.log').open('x') as stream:
        print('D04 assembly=42 revision=1 node=1 primary=1 state=SAFE fault=none '
              'boot=4096 uart_losses=0 stack_free_words=unavailable', file=stream)
        print('D07 stop=saved_reported simulated=1 shutdown=unconfirmed cut=disabled '
              f'live_build=0 observe_ms=15000 request={c.sim_stop_id()} peer=44 '
              f'submitted_ms={event["submitted_ms"]} first_tx_ms={event["first_tx_ms"]} '
              f'accepted_ms={event["accepted_ms"]} final_ms={c.sim_saved_at()}', file=stream)
        for r, name in enumerate(('stop', 'eps', 'radio', 'payload', 'discovery', 'other')):
            stats = b.stats(r)
            fields = ' '.join(f'{key}={stats[key]}' for key in
                              ('high', 'drops', 'bad', 'dup', 'busy', 'skip', 'timeout',
                               'missed', 'errors', 'reject'))
            print('D12', name, fields, file=stream)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('destination', type=Path)
    path = parser.parse_args().destination
    path.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory() as build_dir:
        capture(build(build_dir), path)
