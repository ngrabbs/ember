"""Exercise install and boot checks without touching Docker containers or the VPN."""
import argparse
import json
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest
from unittest.mock import patch

import check_http_port as guard
import install


def response(data):
    return subprocess.CompletedProcess([], 0, json.dumps(data).encode())


def compose(*bindings):
    return response({'services': {'yamcs': {'ports': bindings}}})


DEFAULT = compose({'target': 8090, 'published': '8090', 'protocol': 'tcp'})


class PortGuardTests(unittest.TestCase):
    def setUp(self):
        which = patch('shutil.which', return_value='/usr/bin/tailscale')
        self.which = which.start()
        self.addCleanup(which.stop)
        run = patch('subprocess.run')
        self.run = run.start()
        self.addCleanup(run.stop)

    def test_absent_tailscale_needs_no_probe(self):
        self.which.return_value = None
        guard.check()
        self.run.assert_not_called()

    def test_service_uses_compose_working_directory_and_bounds_both_probes(self):
        self.run.side_effect = [DEFAULT, response({'TCP': {'8090': {}}})]
        with self.assertRaisesRegex(SystemExit, 'owns Yamcs port 8090'):
            guard.check()
        self.assertEqual([call.args[0] for call in self.run.call_args_list], [
            ['docker', 'compose', 'config', '--format', 'json'],
            ['tailscale', 'serve', 'status', '--json'],
        ])
        self.assertIsNone(self.run.call_args_list[0].kwargs['cwd'])
        for call in self.run.call_args_list:
            self.assertTrue(call.kwargs['check'])
            self.assertEqual(call.kwargs['timeout'], 10)

    def test_installer_checks_deployed_project_before_changes(self):
        with tempfile.TemporaryDirectory() as temp:
            repo = Path(temp).resolve()
            project = repo / 'ground/yamcs'
            project.mkdir(parents=True)
            (project / '.env').write_text('EMBER_HTTP_PORT=9001\n')
            password = repo / 'password'
            password.write_text('test-only')
            args = argparse.Namespace(repo=repo, hotspot_password_file=password)
            self.run.side_effect = [compose({'target': 8090, 'published': '9001'}),
                                    response({'TCP': {'9001': {}}})]
            with patch('os.geteuid', return_value=0), \
                    patch.object(Path, 'mkdir', side_effect=AssertionError('Unexpected install write')):
                with self.assertRaisesRegex(SystemExit, 'owns Yamcs port 9001'):
                    install.install(args)
            self.assertEqual(self.run.call_args_list[0].kwargs['cwd'], project)

    def test_only_http_tcp_bindings_count(self):
        config = compose({'target': 8090, 'published': 9001},
                         {'target': 8090, 'published': '9002'},
                         {'target': 8090, 'published': '8090', 'protocol': 'udp'},
                         {'target': 10019, 'published': '10019'})
        self.run.side_effect = [config, response({'TCP': {'8090': {}, '10019': {}}}),
                                config, response({'TCP': {'9002': {}}})]
        guard.check()
        with self.assertRaisesRegex(SystemExit, 'owns Yamcs port 9002'):
            guard.check()

    def test_no_serve_rules(self):
        self.run.side_effect = [DEFAULT, response({}), DEFAULT, response({'TCP': {}})]
        guard.check()
        guard.check()

    def test_unavailable_status_stops_startup_without_leaking_output(self):
        for failure, reason in [
            (subprocess.TimeoutExpired('tailscale', 10), 'timed out'),
            (subprocess.CalledProcessError(1, 'tailscale', stderr=b'private'), 'exit 1'),
            (PermissionError(13, 'Permission denied'), 'Permission denied'),
            (subprocess.CompletedProcess([], 0, b'private'), 'invalid JSON'),
            (response(None), 'JSON object'),
            (response({'TCP': []}), 'malformed'),
            (response({'TCP': {'invalid': {}}}), 'malformed'),
            (response({'error': 'private'}), 'malformed'),
        ]:
            with self.subTest(reason=reason):
                self.run.side_effect = [DEFAULT, failure]
                with self.assertRaisesRegex(SystemExit, reason) as error:
                    guard.check()
                self.assertNotIn('private', str(error.exception))

    def test_bad_compose_config_never_guesses_a_port(self):
        for config in [response({}), compose(), compose({'target': 8090}),
                       compose({'target': 8090, 'published': '65536'}),
                       subprocess.CalledProcessError(1, 'docker')]:
            with self.subTest(config=config):
                self.run.side_effect = [config]
                with self.assertRaisesRegex(SystemExit, 'Cannot verify Yamcs port'):
                    guard.check()


class ComposeConfigTests(unittest.TestCase):
    @unittest.skipUnless(shutil.which('docker') or shutil.which('docker-compose'),
                         'Requires Docker Compose for local config rendering')
    def test_real_overlays_and_environment_precedence(self):
        pi = Path(__file__).resolve().parent
        with tempfile.TemporaryDirectory() as temp:
            project = Path(temp)
            for source in (pi.parent / 'yamcs/compose.yaml', pi / 'compose.boot.yaml',
                           pi.parent / 'yamcs/compose.operational.yaml'):
                shutil.copy2(source, project)
            (project / '.env').write_text(
                'COMPOSE_FILE=compose.yaml:compose.boot.yaml:compose.operational.yaml\n'
                'EMBER_HTTP_PORT="9001" # deployment override\n')
            run = subprocess.run
            standalone = shutil.which('docker-compose')

            serve_port = '9001'

            def probe(command, **kwargs):
                if command[0] == 'tailscale':
                    return response({'TCP': {serve_port: {}}})
                if standalone:
                    command = [standalone, *command[2:]]
                return run(command, **kwargs)

            with patch.dict(os.environ, {'PATH': os.environ['PATH']}, clear=True), \
                    patch('shutil.which', return_value='tailscale'), patch('subprocess.run', probe):
                with self.assertRaisesRegex(SystemExit, 'owns Yamcs port 9001'):
                    guard.check(project)
                serve_port = '8090'
                guard.check(project)
                os.environ['EMBER_HTTP_PORT'] = '9002'
                self.assertEqual(guard.published_ports(project), {9002})
                guard.check(project)
                os.environ['EMBER_HTTP_PORT'] = ''
                with self.assertRaisesRegex(SystemExit, 'owns Yamcs port 8090'):
                    guard.check(project)
