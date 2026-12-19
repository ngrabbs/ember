"""Foreground D07 bench service on a preconfigured Jetson CAN A. No autostart."""
import argparse
from concurrent.futures import ThreadPoolExecutor
import fcntl
import json
import logging
import os
from pathlib import Path
import secrets
import select
import shutil
import socket
import stat
import struct
import subprocess
import time
from contextlib import ExitStack

if __package__:
    from . import engineering_a as d07
    from . import protocol as can
else:
    import engineering_a as d07
    import protocol as can


def ms():
    return time.monotonic_ns() // 1000000


def sync_tree(root):
    """Sync a private, quiescent run tree bottom up, including its parent entry."""
    def sync(path, directory):
        flags = os.O_RDONLY | os.O_NOFOLLOW | os.O_NONBLOCK
        if directory:
            flags |= os.O_DIRECTORY
        fd = os.open(path, flags)
        try:
            if not directory and not stat.S_ISREG(os.fstat(fd).st_mode):
                raise ValueError('unexpected evidence file')
            os.fsync(fd)
        finally:
            os.close(fd)

    def visit(path):
        if not stat.S_ISDIR(path.lstat().st_mode):
            raise ValueError('invalid run directory')
        for child in path.iterdir():
            mode = child.lstat().st_mode
            if stat.S_ISDIR(mode):
                visit(child)
            elif stat.S_ISREG(mode):
                sync(child, False)
            else:
                raise ValueError('links and special files are not evidence')
        sync(path, True)

    visit(root)
    sync(root.parent, True)


def storage(root, thermal):
    free = min(shutil.disk_usage(root).free >> 20, 0xfffffffe)
    writable = free and os.access(root, os.W_OK | os.X_OK) and not os.statvfs(root).f_flag & os.ST_RDONLY
    temp = -32768
    if thermal:
        try:
            value = int(thermal.read_text()) // 100
            if -32768 < value <= 32767:
                temp = value
        except (ValueError, OSError):
            pass
    return free, temp, bool(writable)


class Work:
    """One job at a time, with independent bounded health sampling."""
    def __init__(self, root, pool, thermal=None):
        self.directory = root.lstat()
        if not stat.S_ISDIR(self.directory.st_mode) or root.resolve() == Path('/'):
            raise ValueError('use a private run directory')
        self.root, self.pool, self.thermal = root, pool, thermal
        self.sampler = ThreadPoolExecutor(max_workers=1, thread_name_prefix='health')
        self.closed = self.failed = False
        self.active = self.reading = self.cached = None
        self._writing = False
        self.completed = self.flags = 0
        self.last = self.submitted = self.next = -1

    def _collect(self):
        if self.active and self.active.done():
            try:
                self.active.result()
                self.completed += 1
            except Exception:
                self.failed = True
            self.active = None
            self.flags = 0

    def write(self, name, data):
        """Create a result or metadata file from the admitted job, under the run root."""
        if not self._writing or self._write_failed:
            raise RuntimeError('no active writer or previous write failed')
        # Latch failure even when the caller catches a write or close error.
        self._write_failed = True
        relative = Path(name)
        if relative.is_absolute() or '..' in relative.parts or not relative.name:
            raise ValueError('require a relative evidence path')
        if not os.path.samestat(self.directory, self.root.lstat()):
            raise OSError('run directory changed')
        path = self.root
        for part in relative.parts[:-1]:
            path /= part
            if not stat.S_ISDIR(path.lstat().st_mode):
                raise ValueError('invalid evidence directory')
        with (path / relative.name).open('xb') as writer:
            if writer.write(data) != len(data):
                raise OSError('short evidence write')
            writer.flush()
            os.fsync(writer.fileno())
        self._written = True
        self._write_failed = False

    def _run_job(self, job):
        self._writing = True
        self._written = self._write_failed = False
        try:
            job()
            if self._write_failed or not self._written:
                raise OSError('job did not complete checked evidence writes')
        finally:
            self._writing = False

    def admit(self, job, flags=d07.WRITES):
        """Trusted local jobs use write() for all results, including metadata."""
        self._collect()
        if self.closed or self.failed or self.active:
            return False
        self.active = self.pool.submit(self._run_job, job)
        self.flags = flags
        return True

    def close(self):
        self.closed = True
        self.sampler.shutdown(wait=False)

    def finish(self):
        if not self.closed:
            raise RuntimeError('admission still open')
        active = self.active

        def finalize():
            if active:
                active.result()
            if (self.failed or not os.path.samestat(self.directory, self.root.lstat()) or
                    not storage(self.root, None)[2]):
                raise OSError('work or storage failure')
            sync_tree(self.root)
            if not os.path.samestat(self.directory, self.root.lstat()):
                raise OSError('run directory changed')

        return self.pool.submit(finalize)

    def update(self, now):
        if self.closed:
            return
        self._collect()
        if self.reading and self.reading.done():
            try:
                self.cached = self.reading.result()
                self.last = self.submitted
            except OSError:
                self.cached = None
            self.reading = None
        if not self.reading and now >= self.next:
            self.submitted, self.next = now, now + 1000
            self.reading = self.sampler.submit(storage, self.root, self.thermal)

    def sample(self, now):
        flags = self.flags | d07.WORKER
        if not self.cached or now - self.last >= d07.STALE_MS:
            return d07.Sample(fault=1, flags=flags, completed=self.completed)
        free, temp, writable = self.cached
        if writable:
            flags |= d07.STORAGE
        return d07.Sample(free, temp, 2 if self.failed else int(not writable), flags, self.completed)


# Linux UAPI values, including options missing from some Python socket builds.
SO_RXQ_OVFL, SO_TIMESTAMPNS = 40, 35
CAN_ERR_FLAG, MSG_CONFIRM = 0x20000000, 0x800


def open_bus(stack, ids):
    bus = stack.enter_context(socket.socket(socket.AF_CAN, socket.SOCK_RAW, socket.CAN_RAW))
    bus.setsockopt(socket.SOL_CAN_RAW, socket.CAN_RAW_FILTER,
                   b''.join(struct.pack('=II', route, 0xc00007ff) for route in ids))
    bus.setsockopt(socket.SOL_CAN_RAW, socket.CAN_RAW_ERR_FILTER, struct.pack('=I', 0x1fffffff))
    bus.setsockopt(socket.SOL_CAN_RAW, socket.CAN_RAW_RECV_OWN_MSGS, 1)
    bus.setsockopt(socket.SOL_SOCKET, SO_RXQ_OVFL, 1)
    bus.setsockopt(socket.SOL_SOCKET, SO_TIMESTAMPNS, 1)
    bus.bind(('can0',))
    bus.setblocking(False)
    return bus


def receive(bus, peer, limit):
    for _ in range(limit):
        try:
            raw, ancillary, flags, _ = bus.recvmsg(can.CAN_FRAME.size, 128)
        except BlockingIOError:
            return
        stamp = None
        for level, kind, data in ancillary:
            if level == socket.SOL_SOCKET and kind == SO_RXQ_OVFL and any(data):
                raise RuntimeError('CAN receive overflow')
            if level == socket.SOL_SOCKET and kind == SO_TIMESTAMPNS:
                sec, ns = struct.unpack('@ll', data)
                stamp = sec * 1000000000 + ns
        if (flags & (socket.MSG_TRUNC | socket.MSG_CTRUNC) or stamp is None or
                not 0 <= time.time_ns() - stamp < d07.ECHO_MS * 1000000):
            raise RuntimeError('truncated or stale CAN input')
        route, length, data = can.CAN_FRAME.unpack(raw)
        if route & CAN_ERR_FLAG or length > 8:
            raise RuntimeError('CAN fault')
        if flags & MSG_CONFIRM:
            peer.confirm(route, data[:length], ms())
        elif route in (can.DISCOVERY_ID, can.REPLY_ID, d07.STOP_RX):
            raise RuntimeError('second payload responder')
        else:
            peer.feed(route, data[:length], ms())
    raise RuntimeError('CAN receive budget exhausted')


def check_can():
    link, = json.loads(subprocess.check_output(['ip', '-details', '-json', 'link', 'show', 'can0']))
    info = link['linkinfo']['info_data']
    if (not {'UP', 'ECHO'} <= set(link['flags']) or link['mtu'] != 16 or
            {'LOOPBACK', 'LISTEN-ONLY', 'FD'} & set(info.get('ctrlmode', [])) or
            info['state'] != 'ERROR-ACTIVE' or info['bittiming']['bitrate'] != 500000 or
            info['bittiming_const']['name'] != 'mttcan'):
        raise RuntimeError('require active classical 500 kbit/s mttcan with driver echo')


def request_poweroff():
    subprocess.run(['/usr/bin/systemctl', '--no-block', 'poweroff'], check=True, timeout=5)


def run(args):
    poweroff = request_poweroff if args.allow_poweroff else None
    identity = json.loads(Path(__file__).with_name('build_identity.json').read_text())
    with ExitStack() as stack:
        lock = stack.enter_context(open('/run/ember-payload/owner.lock', 'a'))
        fcntl.flock(lock, fcntl.LOCK_EX | fcntl.LOCK_NB)
        check_can()
        pool = stack.enter_context(ThreadPoolExecutor(max_workers=1))
        work = Work(args.run_dir, pool, args.temp_path)
        stack.callback(work.close)
        boot = secrets.randbelow(0x7fffffff) + 1
        if poweroff:
            boot |= 0x80000000
        peer = d07.Peer(identity, boot, args.revision, args.primary, ms(), work,
                        poweroff=poweroff, verified_7w=args.verified_7w, final_ms=args.final_ms)
        control = open_bus(stack, [d07.STOP_TX, d07.STOP_RX])
        routine = open_bus(stack, [can.QUERY_ID, can.DISCOVERY_ID, can.REQUEST_ID, can.REPLY_ID])
        logging.info('boot=%d git=%s live=%s', boot, identity['git'], bool(poweroff))
        previous = peer.stage
        while True:
            work.update(ms())
            receive(control, peer, 16)
            receive(routine, peer, 48)
            frame = peer.tick(ms())
            if frame:
                route, data = frame
                bus = control if route == d07.STOP_RX else routine
                raw = can.CAN_FRAME.pack(route, len(data), data)
                if bus.send(raw) != len(raw):
                    raise RuntimeError('short CAN write')
            if previous != peer.stage:
                logging.info('at_ms=%d origin=%d request=%d stage=%s', ms(), peer.origin,
                             peer.stop_request.request if peer.stop_request else peer.last, peer.stage)
                previous = peer.stage
            if peer.stage in ('failed', 'poweroff_requested', 'simulated'):
                for lane in (peer.control, peer.routine):
                    logging.info('reply_id=%03x busy=%d cached=%d dropped=%d bad=%d',
                                 lane.route, lane.busy, lane.replayed, lane.dropped, lane.reader.errors)
                return int(peer.stage == 'failed')
            select.select([control, routine], [], [], .001)


if __name__ == '__main__':
    logging.basicConfig(level=logging.INFO)
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--primary', choices=['A', 'B'], required=True)
    parser.add_argument('--revision', type=int, required=True)
    parser.add_argument('--run-dir', type=Path, required=True)
    parser.add_argument('--temp-path', type=Path, help='optional verified millidegree C sensor')
    parser.add_argument('--allow-poweroff', action='store_true')
    parser.add_argument('--verified-7w', action='store_true')
    parser.add_argument('--final-ms', type=int)
    raise SystemExit(run(parser.parse_args()))
