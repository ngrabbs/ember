"""Run retirement against disposable starter configurations and archives."""
import contextlib
import io
from pathlib import Path
import tempfile
import unittest

from prepare_operational import operational_config, prepare


BEGIN = '# BEGIN grabbs-ground timeline default'
END = '# END grabbs-ground timeline default'
BLOCK = f'{BEGIN}\ntimeline:\n  default: grabbs-ground\n{END}\n'
INSTANCES = ('instances:\n  - ember\n  - grabbs-ground\n  - ember-bench\n'
             '  - myproject\n  - ember-lte\n')
ACTIVE = 'instances:\n  - ember\n  - ember-bench\n'
OTHER = 'unrelated:\n  - grabbs-ground\n  - ember-bench\n# keep this comment\n'


class RetirementTests(unittest.TestCase):
    def test_repeated_preparation_preserves_unrelated_settings_and_archive(self):
        for location, original in [
            ('start', BLOCK + INSTANCES + OTHER),
            ('middle', INSTANCES + BLOCK + OTHER),
            ('end without newline', INSTANCES + OTHER + BLOCK.rstrip()),
            ('adjacent blocks', INSTANCES + BLOCK + BLOCK + OTHER),
        ]:
            with self.subTest(location=location), tempfile.TemporaryDirectory() as temp:
                root = Path(temp)
                etc = root / 'src/main/yamcs/etc'
                etc.mkdir(parents=True)
                (etc.parent / 'mdb').mkdir()
                main = etc / 'yamcs.yaml'
                main.write_text(original)
                (etc / 'yamcs.ember.yaml').write_text(
                    'services: []\ndataLinks: []\nstreamConfig:\n  tc:\n    - name: tc_realtime\n')
                retired = etc / 'yamcs.grabbs-ground.yaml'
                retired.write_text('services: []\n')
                archive = root / 'yamcs-data/grabbs-ground/history'
                archive.parent.mkdir(parents=True)
                archive.write_bytes(b'keep')
                for _ in range(2):
                    with contextlib.redirect_stdout(io.StringIO()):
                        prepare(root)
                    self.assertEqual(main.read_text(), ACTIVE + OTHER)
                    self.assertEqual(retired.read_text(), 'services: []\n')
                    self.assertEqual(archive.read_bytes(), b'keep')
                backups = sorted((root / '.unified-backups').glob('*/yamcs.yaml'))
                self.assertEqual([path.read_text() for path in backups], [original, ACTIVE + OTHER])

    def test_incomplete_markers_are_rejected(self):
        for malformed in [BEGIN, END, BEGIN + '\n' + BLOCK, BEGIN + '\n# ' + END]:
            with self.subTest(markers=malformed), self.assertRaisesRegex(ValueError, 'timeline'):
                operational_config(ACTIVE + malformed)

    def test_only_complete_marker_lines_match_and_final_newline_is_optional(self):
        prefix = '# example ' + BEGIN + '\n  ' + END + '\n'
        self.assertEqual(operational_config(prefix + INSTANCES.rstrip()), prefix + ACTIVE)
        self.assertEqual(operational_config('instances:\n  - ember'), ACTIVE)

    def test_explicit_legacy_history_survives_repeated_cleanup(self):
        expected = 'instances:\n  - ember\n  - ember-uhf\n  - ember-lte\n  - ember-bench\n'
        for original in [INSTANCES, expected]:
            self.assertEqual(operational_config(original, ['ember-lte', 'ember-uhf']), expected)

    def test_missing_or_duplicate_primary_instance_is_rejected(self):
        for text in ['other:\n  - ember\n', ACTIVE + '  - ember\n']:
            with self.assertRaisesRegex(ValueError, 'ember instance'):
                operational_config(text)
