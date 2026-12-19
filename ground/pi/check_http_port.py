#!/usr/bin/env python3
"""Reject Tailscale Serve rules that compete with Yamcs's published HTTP port."""
import json
import shutil
import subprocess


def read_config(command, *, cwd=None):
    """Keep command output private. Compose can render credentials."""
    name = ' '.join(command)
    try:
        result = subprocess.run(command, cwd=cwd, capture_output=True, timeout=10, check=True)
        config = json.loads(result.stdout)
    except subprocess.TimeoutExpired:
        raise SystemExit(f'Cannot verify Yamcs port: {name} timed out after 10 s.')
    except subprocess.CalledProcessError as error:
        raise SystemExit(f'Cannot verify Yamcs port: {name} failed (exit {error.returncode}). '
                         'Check daemon availability and service user permissions.')
    except OSError as error:
        raise SystemExit(f'Cannot run {name}: {error.strerror or error}.')
    except ValueError:
        raise SystemExit(f'Cannot verify Yamcs port: {name} returned invalid JSON.')
    if not isinstance(config, dict):
        raise SystemExit(f'Cannot verify Yamcs port: expected a JSON object from {name}.')
    return config


def port_number(value):
    value = str(value)
    if not value.isascii() or not value.isdigit() or not 1 <= int(value) <= 65535:
        raise ValueError('Invalid TCP port')
    return int(value)


def published_ports(project_dir):
    # Let Compose apply .env, process overrides and the selected overlays.
    config = read_config(['docker', 'compose', 'config', '--format', 'json'], cwd=project_dir)
    try:
        bindings = config['services']['yamcs']['ports']
        ports = {port_number(item['published']) for item in bindings
                 if str(item['target']) == '8090' and item.get('protocol', 'tcp') == 'tcp'}
    except (KeyError, TypeError, ValueError):
        raise SystemExit('Cannot verify Yamcs port: invalid Compose HTTP port mapping.')
    if not ports:
        raise SystemExit('Cannot verify Yamcs port: Compose must publish Yamcs TCP 8090.')
    return ports


def check(project_dir=None):
    # The starter runs in its Compose working directory. The installer passes
    # the deployed project explicitly because it can run from a source export.
    if not shutil.which('tailscale'):
        return
    ports = published_ports(project_dir)
    status = read_config(['tailscale', 'serve', 'status', '--json'])
    tcp = status.get('TCP', {})
    if not isinstance(tcp, dict) or 'error' in status or 'Error' in status:
        raise SystemExit('Cannot verify Yamcs port: malformed Tailscale Serve status.')
    try:
        listeners = {port_number(port) for port in tcp}
    except ValueError:
        raise SystemExit('Cannot verify Yamcs port: malformed Tailscale Serve TCP settings.')
    conflicts = ports & listeners
    if conflicts:
        port = min(conflicts)
        raise SystemExit(
            f'Tailscale Serve owns Yamcs port {port}. Back up the Serve configuration '
            'and remove the conflicting rule (for TCP forwarding: sudo tailscale serve '
            f'--tcp={port} off), or change the published Yamcs port.')


if __name__ == '__main__':
    check()
