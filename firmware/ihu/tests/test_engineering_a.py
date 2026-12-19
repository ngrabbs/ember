"""Engineering A regression checks using synthetic UIDs and no connected board."""
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest

IHU = Path(__file__).resolve().parents[1]
EA = IHU / 'engineering_a'
TESTS = IHU / 'tests'
KERNEL = os.environ.get('EMBER_FREERTOS_KERNEL_PATH')
sys.path.insert(0, str(EA))
import provision

A = '0123456789abcdeffedcba98'
B = '112233445566778899aabbcc'


class EngineeringATests(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.path = Path(tmp.name)
        self.pair = provision.Assignment(42, 1, provision.uid(A), provision.uid(B), 'A')
        self.register = self.path / 'register'
        self.original = self.register / '42/1'
        self.next = self.register / '42/2'
        self.common = ('--register', self.register, '--assembly', '42')
        self.cc = ['cc', '-std=c11', '-Wall', '-Wextra', '-I' + str(EA),
                   '-I' + str(IHU.parent / 'comms_transport'), str(EA / 'authority.c'), str(EA / 'traffic.c'),
                   str(EA / 'eps_health.c')]

    def cli(self, *args, ok=True):
        result = subprocess.run([sys.executable, EA / 'provision.py', *args],
                                capture_output=True, text=True, timeout=5)
        self.assertEqual(result.returncode, 0 if ok else 2, result.stderr)
        return result.stdout

    def test_y24_dictionary(self):
        sys.path.insert(0, str(IHU.parents[1]))
        self.addCleanup(sys.path.pop, 0)
        from ground.ember.codec import DICTIONARY, pack_fields
        radio = DICTIONARY['can_services']['Y24_RADIO_HEALTH']
        self.assertEqual((radio['node'], radio['request_id'], radio['reply_id'],
                          radio['query_type'], radio['report_type'], radio['body_bytes']),
                         (2, 0x710, 0x711, 0xa8, 0xa9, 32))
        self.assertFalse(any(m['name'] == 'Y24_RADIO_HEALTH' for m in DICTIONARY['messages']))
        rx = dict(version=1, board=24, mode=1, checks=255, reg3=253, clock_status=0,
                  tec=2, rec=3, uptime_ms=4096, decoded=7, rejected=8, dropped=9, rf_queue=0,
                  eflg=0, cnf1=0, cnf2=240, cnf3=134, fault=0, windows=99)
        self.assertEqual(pack_fields(radio['fields'], rx), bytes.fromhex(
            '011801fffd00020300001000000000070000000800000009000000f086000063'))

    def test_pair_cli(self):
        new = ('new', *self.common, '--uid-a', A, '--uid-b', B)
        self.assertIn('revision 1 primary A', self.cli(*new))
        self.cli(*new, ok=False)
        self.assertEqual(provision.Assignment.load(self.original), self.pair)
        read_a, read_b = self.path / 'dump-a', self.path / 'dump-b'
        read_a.write_bytes(self.pair.record('A'))
        read_b.write_bytes(self.pair.record('B'))

        def verify(revision, a=A, b=B, dump_b=read_b, ok=True):
            return self.cli('verify', *self.common, '--revision', str(revision),
                            '--uid-a', a, '--uid-b', b, '--readback-a', read_a,
                            '--readback-b', dump_b, ok=ok)

        self.assertIn('Both UIDs and readbacks match', verify(1))
        verify(1, dump_b=self.original / 'B.bin', ok=False)
        verify(1, dump_b=read_a, ok=False)
        verify(1, a=B, ok=False)
        verify(1, b=A, ok=False)
        self.cli('verify', *self.common, '--revision', '1', '--uid-a', A, '--uid-b', B,
                 '--readback-a', read_a, ok=False)
        transfer = ('transfer', *self.common, '--revision', '1', '--isolated')
        self.cli(*transfer, 'B', ok=False)
        self.assertIn('revision 2 primary B', self.cli(*transfer, 'A'))
        verify(1, ok=False)  # stale, even with matching old dumps
        self.cli('renew', *self.common, '--revision', '1', ok=False)
        self.cli(*transfer, 'A', ok=False)
        next_pair = self.pair.transfer('A')
        read_b.write_bytes(next_pair.record('B'))
        verify(2, ok=False)
        read_a.write_bytes(self.pair.renew().record('A'))  # divergent rev 2, two primaries
        verify(2, ok=False)
        read_a.write_bytes(next_pair.record('A'))
        verify(2)
        self.assertIn('revision 3 primary B', self.cli('renew', *self.common, '--revision', '2'))
        self.assertIn('revision 4 primary A', self.cli('transfer', *self.common, '--revision', '3',
                                                      '--isolated', 'B'))

    def test_exclusive_successor_and_interrupted_issuance(self):
        self.pair.issue(self.register)
        self.pair.renew().issue(self.register)
        with self.assertRaises((OSError, ValueError)):
            self.pair.transfer('A').issue(self.register)
        self.cli('transfer', *self.common, '--revision', '1', '--isolated', 'A', ok=False)
        self.assertEqual(provision.Assignment.load(self.next), self.pair.renew())
        (self.register / '42/3').mkdir()
        self.cli('renew', *self.common, '--revision', '2', ok=False)
        self.cli('renew', *self.common, '--revision', '3', ok=False)
        self.assertFalse((self.register / '42/4').exists())

    def test_concurrent_renew_and_transfer(self):
        self.pair.issue(self.register)

        def run(*action):
            return subprocess.Popen([sys.executable, EA / 'provision.py', *action,
                                     *self.common, '--revision', '1'],
                                    stdout=subprocess.PIPE, stderr=subprocess.PIPE)

        with run('renew') as renew, run('transfer', '--isolated', 'A') as transfer:
            outputs = [p.communicate(timeout=5) for p in (renew, transfer)]
            self.assertEqual(sorted([renew.returncode, transfer.returncode]), [0, 2], outputs)
            expected = self.pair.renew() if renew.returncode == 0 else self.pair.transfer('A')
            self.assertEqual(provision.current(self.register, 42, 2), expected)

    def test_invalid_assignments(self):
        for value in ('0' * 24, 'F' * 24, 'xyz', A[1:], A + '0'):
            with self.assertRaises(ValueError):
                provision.uid(value)
        for assembly, revision, uid_b, primary in ((0, 1, B, 'A'), (42, 0, B, 'A'),
                                                  (42, 1, A, 'A'), (42, 1, B, 'AB')):
            with self.assertRaises(ValueError):
                provision.Assignment(assembly, revision, self.pair.a, provision.uid(uid_b), primary)
        with self.assertRaises(ValueError):
            provision.Assignment(42, provision.MAX_REVISION, self.pair.a, self.pair.b, 'A').renew()
        self.pair.issue(self.register)
        second_primary = provision.Assignment(42, 1, self.pair.a, self.pair.b, 'B')
        for bad in (self.pair.record('A'), second_primary.record('B'), self.pair.transfer('A').record('B'),
                    self.pair.record('B')[:-1], bytes(40)):
            (self.original / 'B.bin').write_bytes(bad)
            with self.assertRaises(ValueError):
                provision.Assignment.load(self.original)

    def test_can_traffic(self):
        binary = self.path / 'traffic'
        subprocess.run([*self.cc, '-Werror', TESTS / 'engineering_a_traffic.c', '-o', binary], check=True)
        subprocess.run([binary], check=True, timeout=5)

    def test_firmware_authority_and_flash(self):
        self.pair.issue(self.register)
        self.pair.transfer('A').issue(self.register)
        binary = self.path / 'authority'
        subprocess.run([*self.cc, '-Werror', TESTS / 'engineering_a_harness.c', '-o', binary], check=True)
        records = [p / node for p in (self.original, self.next) for node in ('A.bin', 'B.bin')]
        subprocess.run([binary, *records], check=True, timeout=5)

    @unittest.skipUnless(KERNEL, 'set EMBER_FREERTOS_KERNEL_PATH to FreeRTOS V11.2.0')
    def test_console_and_watchdog(self):
        kernel = Path(KERNEL)
        self.assertIn('"V11.2.0"', (kernel / 'include/task.h').read_text())
        port = kernel / 'portable/ThirdParty/GCC/Posix'
        (self.path / 'build_identity.h').write_text(
            '#define FW_VERSION "test"\n#define FW_GIT "1234567"\n#define FW_DIRTY 0\n')
        binary = self.path / 'scheduler'
        sources = [kernel / name for name in ('tasks.c', 'queue.c', 'list.c', 'timers.c')]
        includes = [self.path, IHU, IHU / 'stm32', kernel / 'include', port]
        subprocess.run([*self.cc, '-D_GNU_SOURCE', '-pthread', '-DIHU_ENGINEERING_A',
                        *['-I' + str(p) for p in includes], EA / 'main.c', TESTS / 'engineering_a_scheduler.c',
                        *sources, port / 'port.c', port / 'utils/wait_for_event.c', '-o', binary], check=True)
        for scenario, expected in (('PRIMARY', 0), ('MONITOR', 0), ('STALL', 106)):
            with self.subTest(scenario=scenario):
                result = subprocess.run([binary], timeout=6, env={**os.environ, 'EA_TEST_' + scenario: '1'})
                self.assertEqual(result.returncode, expected)
