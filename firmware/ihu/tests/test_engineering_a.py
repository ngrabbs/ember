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
        self.original = self.path / 'original'
        self.next = self.path / 'next'
        self.cc = ['cc', '-std=c11', '-Wall', '-Wextra', '-I' + str(EA),
                   '-I' + str(IHU.parent / 'comms_transport'), str(EA / 'authority.c')]

    def cli(self, *args, ok=True):
        result = subprocess.run([sys.executable, EA / 'provision.py', *args],
                                capture_output=True, text=True, timeout=5)
        self.assertEqual(result.returncode, 0 if ok else 2, result.stderr)
        return result.stdout

    def test_pair_cli(self):
        new = ('new', '--assembly', '42', '--uid-a', A, '--uid-b', B, '--out', self.original)
        self.assertIn('revision 1 primary A', self.cli(*new))
        self.cli(*new, ok=False)
        self.assertEqual(provision.Assignment.load(self.original), self.pair)
        dump = self.path / 'readback'
        verify = ('verify', '--pair', self.original, '--node', 'A', '--readback', dump, '--uid')
        dump.write_bytes(self.pair.record('A'))
        self.cli(*verify, A)
        self.cli('verify', '--pair', self.original, '--node', 'A', '--readback',
                 self.original / 'A.bin', '--uid', A, ok=False)
        self.cli(*verify, B, ok=False)
        dump.write_bytes(self.pair.record('B'))
        self.cli(*verify, A, ok=False)
        transfer = ('transfer', '--previous', self.original, '--out', self.next, '--isolated')
        self.cli(*transfer, 'B', ok=False)
        self.assertIn('revision 2 primary B', self.cli(*transfer, 'A'))
        self.assertIn('revision 3 primary B', self.cli('renew', '--previous', self.next,
                                                      '--out', self.path / 'renewed'))
        self.assertEqual(provision.Assignment.load(self.next).transfer('B').primary, 'A')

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
        self.pair.write(self.original)
        second_primary = provision.Assignment(42, 1, self.pair.a, self.pair.b, 'B')
        for bad in (self.pair.record('A'), second_primary.record('B'), self.pair.transfer('A').record('B'),
                    self.pair.record('B')[:-1], bytes(40)):
            (self.original / 'B.bin').write_bytes(bad)
            with self.assertRaises(ValueError):
                provision.Assignment.load(self.original)

    def test_firmware_authority_and_flash(self):
        self.pair.write(self.original)
        self.pair.transfer('A').write(self.next)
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
