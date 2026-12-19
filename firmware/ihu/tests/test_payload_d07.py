"""Offline D07 regression tests. No CAN device, camera or power privileges."""
from concurrent.futures import Future, ThreadPoolExecutor
from pathlib import Path
import os
import struct
import sys
import tempfile
import threading
import unittest
from unittest.mock import Mock, patch

sys.path.insert(0, str(Path(__file__).resolve().parents[3]))
from firmware.payload import engineering_a as d, jetson, protocol as can
from ground.ember.codec import DICTIONARY, pack_fields

IDENTITY = dict(git='ab'*20, dirty=0, version='0.8.0')
ORIGIN = 0x1000


class JetsonTests(unittest.TestCase):
    def setUp(self):
        self.calls = []
        self.work = Mock()
        self.work.sample.return_value = d.Sample(321, -90, flags=d.STORAGE | d.WORKER)
        self.work.finish.return_value = Future()
        self.start()

    def start(self, live=False, primary='A'):
        self.boot = 42 | (int(live) << 31)
        self.peer = d.Peer(IDENTITY, self.boot, 1, primary, 0, self.work,
                           poweroff=(lambda: self.calls.append('mock')) if live else None,
                           final_ms=500, verified_7w=live)
        self.target = struct.pack('>I', self.boot)
        self.origin = ORIGIN + (0x800 if primary == 'B' else 0)
        self.now = 10

    def query(self, kind, seq, body=b'', origin=None, route=None, version=1):
        sender = origin or self.origin
        packet = can.Packet(kind, sender, sender, seq, body, version)
        for frame in can.fragments(packet):
            self.peer.feed(route or (d.STOP_TX if kind == d.STOP else can.REQUEST_ID),
                           frame, self.now)
            self.now += 2

    def reply(self, route=can.REPLY_ID, confirm_last=True):
        reader = can.Reassembler(route)
        for _ in range(20):
            frame = self.peer.tick(self.now)
            self.assertIsNotNone(frame)
            self.assertEqual(frame[0], route)
            p = reader.feed(*frame, self.now / 1000)
            if p is None or confirm_last:
                self.peer.confirm(*frame, self.now)
            self.now += 2
            if p:
                self.assertEqual((p.origin, p.sender), (self.origin, self.boot))
                self.last = frame
                return p
        self.fail('incomplete reply')

    def handshake(self):
        self.peer.feed(can.QUERY_ID, struct.pack('>BBHI', 1, 4, 1, self.origin), self.now)
        f = self.peer.tick(self.now)
        self.assertEqual(f, (can.DISCOVERY_ID, bytes.fromhex('01040001') + self.target))
        self.peer.confirm(*f, self.now)
        self.query(can.HELLO, 1)
        self.assertEqual(self.reply().kind, can.HELLO_ACK)
        self.query(can.IDENT, 2)
        self.assertEqual(self.reply().payload[24:28], self.target)
        self.query(can.STATUS, 3)
        return self.reply()

    def accept(self):
        self.query(d.STOP, 4, self.target)
        self.work.close.assert_called_once()
        self.work.finish.assert_not_called()
        a = self.reply(d.STOP_RX)
        self.assertEqual((a.kind, a.request), (d.ACCEPT, 4))
        self.work.finish.assert_called_once()
        return a

    def test_dictionary_and_simulation(self):
        services = DICTIONARY['can_services']
        h, s = services['JETSON_HEALTH'], services['JETSON_STOP']
        for service in (h, s):
            self.assertEqual((service['error_type'], service['errors']['BUSY']), (can.ERROR, d.ERR_BUSY))
        self.assertEqual(s['errors']['WORK_FAILED'], 11)
        self.assertEqual((h['request_id'], h['reply_id'], h['query_type'], h['report_type']),
                         (0x740, 0x741, can.STATUS, can.STATUS_ACK))
        self.assertEqual((s['request_id'], s['reply_id'], s['query_type'], s['accept_type'],
                          s['saved_type']), (0x690, 0x691, d.STOP, d.ACCEPT, d.SAVED))
        self.assertFalse(any(m['name'].startswith('JETSON_') for m in DICTIONARY['messages']))
        report = self.handshake()
        fields = dict(version=2, node=4, state=1, detector_profile=0, boot=42, uptime_ms=84,
                      flags=0x306, free_mib=321, completed=0, temp_dc=-90, fault=0)
        self.assertEqual(report.payload, pack_fields(h['fields'], fields))
        self.assertEqual(self.target, pack_fields(s['request_fields'], dict(boot=42)))
        a = self.accept()
        progress = dict(version=1, flags=0x81, reserved=0, boot=42)
        self.assertEqual(a.payload, pack_fields(s['fields'], progress))
        self.query(d.STOP, 4, self.target)
        self.query(can.FIRE_CHECK, 5)
        self.assertIsNone(self.peer.tick(self.now))
        self.work.finish.return_value.set_result(None)
        b = self.reply(d.STOP_RX)
        self.assertEqual((b.kind, b.request), (d.SAVED, 4))
        self.assertEqual(b.payload, pack_fields(s['fields'], dict(progress, flags=0x8f)))
        self.peer.tick(self.now)
        self.assertEqual(self.peer.stage, 'simulated')
        self.assertFalse(self.calls)

    def test_replay_session_and_wrong_routes(self):
        self.query(d.STOP, 1, self.target)
        self.handshake()
        for args in [dict(origin=0x1800), dict(origin=0x1001), dict(version=2),
                     dict(route=can.REQUEST_ID)]:
            self.query(d.STOP, 4, self.target, **args)
        self.query(d.STOP, 4, self.target + b'x')
        self.query(d.STOP, 4, bytes(4))
        self.query(d.STOP, 3, self.target)
        self.query(can.FIRE_CHECK, 4)
        self.query(can.STATUS, 4, route=d.STOP_TX)
        self.now = self.peer.health_until
        self.query(d.STOP, 4, self.target)
        self.assertIsNone(self.peer.tick(self.now))
        self.work.close.assert_not_called()

    def test_opt_in_and_final_echo(self):
        for config in [dict(), dict(verified_7w=True), dict(final_ms=100)]:
            with self.assertRaises(ValueError):
                d.Peer(IDENTITY, 0x8000002a, 1, 'A', 0, self.work, poweroff=Mock(), **config)
        self.start(True, 'B')
        self.handshake()
        self.assertEqual(self.accept().payload[1], 1)
        self.work.finish.return_value.set_result(None)
        b = self.reply(d.STOP_RX, False)
        self.assertEqual(b.payload[1], 15)
        self.peer.tick(self.now)
        self.assertFalse(self.calls)
        self.peer.confirm(*self.last, self.now)
        self.assertFalse(self.calls)
        self.peer.tick(self.now)
        self.query(d.STOP, 5, self.target)
        self.peer.tick(self.now)
        self.assertEqual(self.calls, ['mock'])

    def test_storage_error_never_sends_saved(self):
        self.start(True)
        self.handshake()
        self.accept()
        self.work.finish.return_value.set_exception(OSError('flush failed'))
        self.assertEqual(self.reply(d.STOP_RX).kind, can.ERROR)
        self.assertEqual(self.peer.stage, 'failed')
        self.assertFalse(self.calls)

    def test_expiry_and_authority_loss(self):
        self.start(True)
        self.handshake()
        self.accept()
        self.work.finish.return_value.set_result(None)
        with self.assertRaises(TimeoutError):
            self.peer.tick(self.peer.deadline)
        self.assertFalse(self.calls)

    def test_lost_final_echo(self):
        self.start(True)
        self.handshake()
        self.accept()
        self.work.finish.return_value.set_result(None)
        self.reply(d.STOP_RX, False)
        with self.assertRaises(TimeoutError):
            self.peer.tick(self.now + 50)
        self.assertFalse(self.calls)

    def test_changed_primary_before_poweroff(self):
        self.start(True)
        self.handshake()
        self.accept()
        self.work.finish.return_value.set_result(None)
        self.reply(d.STOP_RX)
        with self.assertRaises(RuntimeError):
            self.peer.feed(can.QUERY_ID, bytes.fromhex('0101000200001001'), self.now)
        self.peer.tick(self.now)
        self.assertFalse(self.calls)

    def test_on_time_final_echo_delayed_dispatch_and_duplicate(self):
        self.start(True)
        self.handshake()
        self.accept()
        self.work.finish.return_value.set_result(None)
        self.now = self.peer.deadline - 15
        saved = self.reply(d.STOP_RX)
        self.assertEqual(self.now - 2, self.peer.deadline - 1)
        self.assertEqual(self.peer.stage, 'confirmed')
        self.assertFalse(self.calls)
        self.peer.tick(self.now)
        self.assertEqual(self.calls, ['mock'])
        self.query(d.STOP, 4, self.target)
        self.assertEqual(self.reply(d.STOP_RX), saved)
        self.peer.tick(self.now)
        self.assertEqual(self.calls, ['mock'])
        self.work.close.assert_called_once()
        self.work.finish.assert_called_once()

    def test_late_final_echo_does_not_dispatch(self):
        self.start(True)
        self.handshake()
        self.accept()
        self.work.finish.return_value.set_result(None)
        self.now = self.peer.deadline - 15
        self.reply(d.STOP_RX, False)
        with self.assertRaises(TimeoutError):
            self.peer.confirm(*self.last, self.peer.deadline)
        self.assertFalse(self.calls)

    def test_failed_poweroff_is_one_attempt(self):
        self.start(True)
        self.peer.poweroff = Mock(side_effect=OSError('systemd refused'))
        self.handshake()
        self.accept()
        self.work.finish.return_value.set_result(None)
        self.reply(d.STOP_RX)
        with self.assertRaises(OSError):
            self.peer.tick(self.now)
        self.peer.tick(self.now + 1)
        self.peer.poweroff.assert_called_once()

    def test_cached_status_cannot_refresh_stop_or_cross_sessions(self):
        original = self.handshake()
        until = self.peer.health_until
        self.now = until - 5
        self.query(can.STATUS, 3)
        self.assertEqual(self.reply(), original)
        self.work.sample.assert_called_once()
        self.assertEqual(self.peer.health_until, until)
        self.query(d.STOP, 4, self.target)
        self.work.close.assert_not_called()
        self.query(can.STATUS, 3, b'conflict')
        self.query(can.HELLO, 3)
        self.assertIsNone(self.peer.tick(self.now))
        self.peer.feed(can.QUERY_ID, bytes.fromhex('0104000200001001'), self.now)
        probe = self.peer.tick(self.now)
        self.peer.confirm(*probe, self.now)
        self.query(can.STATUS, 3)
        self.query(can.STATUS, 3, origin=ORIGIN+1)
        self.assertIsNone(self.peer.tick(self.now))

    def test_bounded_busy_and_cached_rejection(self):
        self.handshake()
        self.query(can.STATUS, 4)
        self.query(can.STATUS, 5, b'bad')
        self.query(can.STATUS, 5, origin=0x1800)
        self.assertEqual(self.peer.routine.busy, 0)
        self.query(can.STATUS, 5)
        self.query(can.STATUS, 6)
        self.assertEqual((self.peer.routine.busy, self.peer.routine.dropped), (1, 3))
        first = self.reply()
        self.assertEqual((first.kind, first.request), (can.STATUS_ACK, 4))
        until = self.peer.health_until
        busy = self.reply()
        self.assertEqual(busy, can.Packet(can.ERROR, self.boot, self.origin, 5, bytes([5])))
        self.assertIsNone(self.peer.tick(self.now))
        self.query(can.STATUS, 5)
        self.assertEqual(self.reply(), busy)
        self.assertEqual(self.peer.health_until, until)
        self.assertEqual(self.work.sample.call_count, 2)

    def test_busy_does_not_steal_shutdown_identity(self):
        self.handshake()
        self.query(d.STOP, 4, self.target)
        self.query(d.STOP, 5, self.target)
        self.query(can.STATUS, 6)
        self.assertEqual(self.reply(d.STOP_RX).request, 4)
        deadline = self.peer.deadline
        self.assertEqual(self.reply(d.STOP_RX),
                         can.Packet(can.ERROR, self.boot, self.origin, 5, bytes([5])))
        self.assertEqual(self.reply(), can.Packet(can.ERROR, self.boot, self.origin, 6, bytes([5])))
        self.assertEqual(self.peer.deadline, deadline)
        self.work.finish.return_value.set_result(None)
        final = self.reply(d.STOP_RX)
        self.assertEqual((final.kind, final.request), (d.SAVED, 4))
        self.work.finish.assert_called_once()

    def test_immediate_drain_finishes_reserved_busy_before_final(self):
        self.handshake()
        self.query(d.STOP, 4, self.target)
        self.query(d.STOP, 5, self.target)
        self.work.finish.return_value.set_result(None)
        self.assertEqual(self.reply(d.STOP_RX).kind, d.ACCEPT)
        self.assertEqual(self.reply(d.STOP_RX),
                         can.Packet(can.ERROR, self.boot, self.origin, 5, bytes([5])))
        self.query(d.STOP, 5, self.target)  # Repeating BUSY cannot starve A6.
        self.query(d.STOP, 6, self.target)
        saved = self.reply(d.STOP_RX)
        self.assertEqual((saved.kind, saved.request), (d.SAVED, 4))
        self.work.finish.assert_called_once()

    def test_real_worker_drain_and_sync(self):
        with tempfile.TemporaryDirectory() as tmp, ThreadPoolExecutor(1) as pool:
            root = Path(tmp)
            work = jetson.Work(root, pool)
            gate = threading.Event()

            def slow_job():
                if not gate.wait(2):
                    raise TimeoutError()
                (root / 'run').mkdir()
                work.write('run/result', b'data')
                work.write('run/metadata', b'{}')

            self.assertTrue(work.admit(slow_job))
            self.assertFalse(work.admit(slow_job))
            work.close()
            self.assertFalse(work.admit(slow_job))
            with patch.object(os, 'fsync', wraps=os.fsync) as sync:
                result = work.finish()
                self.assertFalse(result.done())
                gate.set()
                result.result(3)
                self.assertEqual(sync.call_count, 7)  # both writers, both files again, three dirs
            with patch.object(os, 'fsync', side_effect=OSError('device')):
                with self.assertRaises(OSError):
                    jetson.sync_tree(root)
            (root / 'link').symlink_to(root / 'run')
            with self.assertRaises(ValueError):
                jetson.sync_tree(root)

    def test_long_job_keeps_health_and_stop_available(self):
        for stop_second in (4, 11):
            with self.subTest(second=stop_second), tempfile.TemporaryDirectory() as tmp, \
                    ThreadPoolExecutor(1) as pool:
                self.start()
                self.peer.final_ms = 15000
                work = self.peer.work = jetson.Work(Path(tmp), pool)
                gate = threading.Event()

                def sample(at):
                    work.update(at)
                    # Advance virtual time after the independent sampler runs.
                    # A sampler sharing the occupied job thread will time out.
                    work.reading.result(2)
                    work.update(at + 1)

                def job():
                    if not gate.wait(5):
                        raise TimeoutError()
                    work.write('result', b'observation')
                    work.write('metadata', b'{}')

                sample(0)
                self.handshake()
                self.assertTrue(work.admit(job))
                try:
                    for second in range(1, stop_second + 1):
                        sample(second * 1000)
                        self.now = second * 1000 + 2
                        self.query(can.STATUS, 3 + second)
                        report = d.HEALTH.unpack(self.reply().payload)
                        self.assertEqual((report[2], report[-1]), (d.BUSY, 0))
                        self.assertTrue(report[6] & d.CAPABLE)
                    sent = self.now
                    self.query(d.STOP, 4 + stop_second, self.target)
                    self.assertEqual(self.reply(d.STOP_RX).kind, d.ACCEPT)
                    self.assertLess(self.now - sent, d.SHORT_MS)
                    self.assertTrue(work.closed)
                    self.assertFalse(work.admit(job))
                    self.assertIsNone(self.peer.tick(11999))
                finally:
                    gate.set()
                self.now = 12000
                self.peer.drain.result(2)
                self.assertEqual(self.reply(d.STOP_RX).kind, d.SAVED)

    def test_sampler_failure_still_withholds_permission(self):
        with tempfile.TemporaryDirectory() as tmp, ThreadPoolExecutor(1) as pool:
            work = self.peer.work = jetson.Work(Path(tmp), pool)
            work.update(0)
            work.reading.result(2)
            work.update(1)
            self.handshake()
            with patch.object(jetson, 'storage', side_effect=OSError('media missing')):
                work.update(1000)
                self.assertIsNotNone(work.reading.exception(2))
                work.update(1001)
            self.now = 1002
            self.query(can.STATUS, 4)
            report = d.HEALTH.unpack(self.reply().payload)
            self.assertEqual((report[2], report[-1]), (d.FAULT, 1))
            self.query(d.STOP, 5, self.target)
            self.assertFalse(work.closed)
            work.close()

    def test_original_writer_errors_latched_through_stop(self):
        for failure in ('unchecked', 'flush', 'fsync', 'close'):
            with self.subTest(failure=failure), tempfile.TemporaryDirectory() as tmp, \
                    ThreadPoolExecutor(1) as pool:
                self.start(True)
                work = self.peer.work = jetson.Work(Path(tmp), pool)
                work.update(0)
                work.reading.result(2)
                work.update(1)
                self.handshake()
                gate = threading.Event()
                opened = Path.open
                fsync = os.fsync
                failed = []

                def fail():
                    failed.append(failure)
                    raise OSError('original writer')

                def open_file(path, mode):
                    writer = opened(path, mode)
                    if path.name == 'metadata':
                        if failure == 'flush':
                            writer.flush = fail
                        elif failure == 'close':
                            close = writer.close

                            def close_and_fail():
                                close()
                                fail()
                            writer.close = close_and_fail
                    return writer

                def sync(fd):
                    if failure == 'fsync' and jetson.fcntl.fcntl(fd, jetson.fcntl.F_GETFL) & os.O_ACCMODE:
                        fail()
                    fsync(fd)

                def job():
                    if not gate.wait(5):
                        raise TimeoutError()
                    if failure == 'unchecked':
                        (Path(tmp) / 'result').write_bytes(b'no checked writer')
                        return
                    work.write('result', b'data')
                    try:
                        with patch.object(Path, 'open', open_file), patch.object(os, 'fsync', sync):
                            work.write('metadata', b'{}')
                    except OSError:
                        pass  # Even a caller swallowing a failed second write must not give A6.

                self.assertTrue(work.admit(job))
                try:
                    self.query(d.STOP, 4, self.target)
                    self.assertEqual(self.reply(d.STOP_RX).kind, d.ACCEPT)
                finally:
                    gate.set()
                self.assertIsInstance(self.peer.drain.exception(2), OSError)
                # close() can attempt a second flush on some Python builds.
                self.assertEqual(set(failed), set() if failure == 'unchecked' else {failure})
                error = self.reply(d.STOP_RX)
                self.assertEqual((error.kind, error.request, error.payload), (can.ERROR, 4, bytes([11])))
                self.assertFalse(self.calls)

    def test_worker_failure_and_stale_measurement(self):
        with tempfile.TemporaryDirectory() as tmp, ThreadPoolExecutor(1) as pool:
            work = jetson.Work(Path(tmp), pool)
            work.update(1)
            work.reading.result(3)
            work.update(2)
            self.assertFalse(work.sample(2).fault)
            self.assertTrue(work.sample(3001).fault)
            self.assertTrue(work.admit(lambda: 1/0))
            work.close()
            with self.assertRaises(ZeroDivisionError):
                work.finish().result(3)

    def test_directory_replacement(self):
        with tempfile.TemporaryDirectory() as tmp, ThreadPoolExecutor(1) as pool:
            root = Path(tmp) / 'run'
            root.mkdir()
            work = jetson.Work(root, pool)
            work.close()
            root.rename(root.with_name('detached'))
            root.mkdir()
            with self.assertRaises(OSError):
                work.finish().result(3)

    def test_stop_lane_while_routine_reply_in_progress(self):
        self.handshake()
        self.query(can.STATUS, 4)
        frame = self.peer.tick(self.now)
        self.assertEqual(frame[0], can.REPLY_ID)
        self.query(d.STOP, 5, self.target)
        self.assertEqual(self.reply(d.STOP_RX).kind, d.ACCEPT)
        self.peer.confirm(*frame, self.now)
        self.assertEqual(self.peer.tick(self.now + 2)[0], can.REPLY_ID)
        self.assertFalse(self.calls)

    def test_fault_and_abandoned_fragment(self):
        self.work.sample.return_value = d.Sample(fault=1)
        self.handshake()
        self.query(d.STOP, 4, self.target)
        self.work.close.assert_not_called()
        self.work.sample.return_value = d.Sample(200, flags=d.WORKER | d.STORAGE)
        self.query(can.STATUS, 5)
        self.reply()
        frames = list(can.fragments(can.Packet(d.STOP, ORIGIN, ORIGIN, 6, self.target)))
        self.peer.feed(d.STOP_TX, frames[0], self.now)
        self.now += d.SHORT_MS
        for f in frames[1:]:
            self.peer.feed(d.STOP_TX, f, self.now)
        self.work.close.assert_not_called()

    def test_linux_receive_guards(self):
        bus, peer = Mock(), Mock()
        stamp = (jetson.socket.SOL_SOCKET, jetson.SO_TIMESTAMPNS, struct.pack('@ll', 1, 0))
        drop = (jetson.socket.SOL_SOCKET, jetson.SO_RXQ_OVFL, struct.pack('=I', 1))
        with patch.object(jetson.time, 'time_ns', return_value=1000001000):
            for route, flags, anc in [(d.STOP_TX, 0, [stamp, drop]), (d.STOP_RX, 0, [stamp]),
                                      (jetson.CAN_ERR_FLAG, 0, [stamp]), (d.STOP_TX, 0, [])]:
                bus.recvmsg.return_value = (can.CAN_FRAME.pack(route, 1, b'x'), anc, flags, None)
                with self.assertRaises(RuntimeError):
                    jetson.receive(bus, peer, 16)
            peer.confirm.assert_not_called()
            raw = can.CAN_FRAME.pack(d.STOP_RX, 1, b'x')
            bus.recvmsg.side_effect = [(raw, [stamp], jetson.MSG_CONFIRM, None), BlockingIOError]
            jetson.receive(bus, peer, 16)
            peer.confirm.assert_called_once()

    def test_interface_mode(self):
        import json
        info = dict(state='ERROR-ACTIVE', bittiming={'bitrate': 500000},
                    bittiming_const={'name': 'mttcan'})
        link = dict(flags=['UP', 'ECHO'], mtu=16, linkinfo={'info_data': info})
        with patch.object(jetson.subprocess, 'check_output') as check:
            check.return_value = json.dumps([link])
            jetson.check_can()
            for bad in [dict(mtu=72), dict(flags=['UP'])]:
                check.return_value = json.dumps([{**link, **bad}])
                with self.assertRaises(RuntimeError):
                    jetson.check_can()
