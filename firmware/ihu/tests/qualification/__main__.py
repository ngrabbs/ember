"""Run the Engineering A offline qualification suite from the repository root."""
import argparse
from datetime import datetime, timezone
import hashlib
import json
import os
import resource
from pathlib import Path
import subprocess
import sys
import tempfile

from .bus import build
from .example import capture
from .soak import endurance
from .trace import analyze, read_csv


def write(path, value):
    with path.open('x') as stream:
        json.dump(value, stream, indent=2)
        stream.write('\n')


def checks(out, tmp, full):
    def run(name, *cmd):
        log = out / (name + '.log')
        with log.open('x') as stream:
            result = subprocess.run(cmd, stdout=stream, stderr=subprocess.STDOUT)
        if result.returncode or (name in ('ihu', 'ground', 'bq02') and 'skipped=' in log.read_text()):
            raise SystemExit(f'{name} failed or skipped tests. See {log}')
        print('PASS', name, flush=True)

    py = sys.executable
    tests = Path('firmware/ihu/tests')
    run('ihu', py, '-m', 'unittest', 'discover', '-s', tests, '-v',
        '-p', 'test*.py' if full else 'test_qualification*.py')
    if not full:
        return
    run('ground', py, '-m', 'unittest', 'discover', '-s', 'ground/ember', '-v')
    run('eps', py, '-m', 'firmware.eps.bench')
    run('bq02', py, 'firmware/eps/bench_peer/tests/test_peer.py', '-v')
    run('radio', py, 'firmware/transceiver/tests/check.py')
    run('rx', py, 'firmware/transceiver/tests/rx_decode_check.py')
    run('generate', py, 'ground/ember/generate_c.py', tmp/'wire.h')
    transport = Path('firmware/comms_transport')
    shared = Path('firmware/shared/ember_protocol')
    ea = tests.parent/'engineering_a'
    cc = ['cc', '-std=c11', '-Wall', '-Wextra', '-Werror', '-I', transport]
    for source in sorted((transport/'tests').glob('*.c')):
        binary = tmp/source.stem
        run(source.stem+'-build', *cc, '-I', shared, '-I', tmp, source,
            shared/'protocol.c', '-o', binary)
        run(source.stem, binary)
    for name in ('traffic', 'power'):
        options = ['-DD08_POWER_SIM', '-DCHECK_GATES', ea/'eps_power.c'] if name == 'power' else []
        run(name+'-build', *cc, '-I', ea, '-I', tests, '-O1', '-g', '-DIHU_ENGINEERING_A',
            '-fsanitize=address,undefined', '-fno-sanitize-recover=all', *options,
            ea/'authority.c', ea/'traffic.c', ea/'eps_health.c',
            tests/f'engineering_a_{name}.c', '-o', tmp/name)
        run(name, tmp/name)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('output', type=Path, help='new evidence directory outside Git')
    parser.add_argument('--full', action='store_true', help='include RTOS and cross-project host tests')
    parser.add_argument('--seconds', type=int, default=60, help='simulated steady polling interval')
    args = parser.parse_args()
    if not 1 <= args.seconds <= 86400:
        parser.error('select 1 to 86400 simulated seconds')
    if args.full and not os.environ.get('EMBER_FREERTOS_KERNEL_PATH'):
        parser.error('full checks require EMBER_FREERTOS_KERNEL_PATH (V11.2.0)')
    out = args.output.resolve()
    if out.exists() or out.is_relative_to(Path.cwd()):
        parser.error('use a new directory outside the checkout')
    out.mkdir(parents=True)
    os.environ['PYTHONDONTWRITEBYTECODE'] = '1'
    manifest = dict(evidence='host simulation', hardware='unverified', full=args.full,
                    started=datetime.now(timezone.utc).isoformat(), python=sys.version,
                    git=subprocess.check_output(['git', 'rev-parse', 'HEAD'], text=True).strip(),
                    dirty=bool(subprocess.check_output(['git', 'status', '--porcelain'])),
                    compiler=subprocess.check_output(['cc', '--version'], text=True).splitlines()[0])
    write(out/'configuration.json', manifest)
    with tempfile.TemporaryDirectory() as tmp:
        checks(out, Path(tmp), args.full)
        c = build(tmp)
        capture(c, out)
        with (out/'simulated.csv').open(newline='') as stream, (out/'simulated.log').open() as uart:
            report = analyze(read_csv(stream), 4096, uart, offset=0, uncertainty=0)
        write(out/'trace.json', report)
        if report['findings']:
            raise SystemExit('unexpected findings in simulated STOP trace')
        baseline = resource.getrusage(resource.RUSAGE_SELF).ru_maxrss
        result = endurance(c, args.seconds)
        peak = resource.getrusage(resource.RUSAGE_SELF).ru_maxrss
        result['host_process_peak_rss'] = dict(before=baseline, after=peak,
                                               unit='bytes' if sys.platform == 'darwin' else 'KiB')
        write(out/'soak.json', result)
        if result['failures']:
            raise SystemExit('endurance failed, inspect soak.json')
    hashes = {f.name: hashlib.sha256(f.read_bytes()).hexdigest() for f in sorted(out.iterdir())}
    write(out/'sha256.json', hashes)
    print(f'PASS host simulation, {result["frames"]} steady frames. Evidence in {out}')


if __name__ == '__main__':
    main()
