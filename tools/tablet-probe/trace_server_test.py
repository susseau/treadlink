#!/usr/bin/env python3
"""Tests the POST /log/<session> limits of trace_server.py over real HTTP on a free local port.

The limits are written out here, so a changed limit in trace_server.py fails a test.

Run: python3 tools/tablet-probe/trace_server_test.py
Cleanup: none needed, the output directory is temporary and the server stops with each test.
"""
import http.client
import socket
import sys
import tempfile
import threading
import time
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import trace_server

TABLET = "127.0.0.1"
OTHER_CLIENT = "127.0.0.2"
MIB = 1 << 20


class TraceServerTest(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.out_dir = Path(tmp.name)
        self.server = trace_server.make_server(self.out_dir, TABLET, 0)
        self.addCleanup(self.server.server_close)
        self.addCleanup(self.server.shutdown)
        threading.Thread(target=self.server.serve_forever, daemon=True).start()

    def post(self, path, body=b"", content_length=None, client=TABLET):
        conn = http.client.HTTPConnection("127.0.0.1", self.server.server_address[1], timeout=5,
                                          source_address=(client, 0))
        self.addCleanup(conn.close)
        conn.putrequest("POST", path)
        if content_length is not None:
            conn.putheader("Content-Length", content_length)
        conn.endheaders()
        conn.send(body)
        return conn.getresponse().status

    # A client that announces 10 bytes and has sent only the given ones
    def open_unfinished_post(self, sent=b""):
        sock = socket.create_connection(("127.0.0.1", self.server.server_address[1]), timeout=5)
        self.addCleanup(sock.close)
        sock.sendall(b"POST /log/s1 HTTP/1.1\r\nContent-Length: 10\r\n\r\n" + sent)
        return sock

    def status_of(self, sock):
        return int(sock.recv(64).split()[1])

    # The server takes the unfinished requests in its own threads
    def wait_for_free_writes(self, count):
        deadline = time.monotonic() + 2
        while self.server.free_writes._value != count and time.monotonic() < deadline:
            time.sleep(0.02)
        self.assertEqual(self.server.free_writes._value, count)

    def files(self):
        return sorted(p.name for p in self.out_dir.iterdir())

    def test_lines_are_appended_to_the_session_file(self):
        self.assertEqual(self.post("/log/s1", b"a\n", "2"), 204)
        self.assertEqual(self.post("/log/s1", b"b\n", "2"), 204)
        self.assertEqual((self.out_dir / "ftms-trace-s1.txt").read_bytes(), b"a\nb\n")

    def test_missing_length_is_refused_without_a_file(self):
        self.assertEqual(self.post("/log/s1"), 411)
        self.assertEqual(self.files(), [])

    def test_negative_length_is_refused_without_a_file(self):
        self.assertEqual(self.post("/log/s1", content_length="-1"), 411)
        self.assertEqual(self.files(), [])

    def test_body_of_1_mib_is_stored(self):
        self.assertEqual(self.post("/log/s1", b"a" * MIB, str(MIB)), 204)
        self.assertEqual((self.out_dir / "ftms-trace-s1.txt").stat().st_size, MIB)

    def test_body_over_1_mib_is_refused_without_a_file(self):
        self.assertEqual(self.post("/log/s1", content_length=str(MIB + 1)), 413)
        self.assertEqual(self.files(), [])

    def test_traces_fill_the_directory_up_to_256_mib(self):
        with open(self.out_dir / "ftms-trace-old.txt", "wb") as out:
            out.truncate(256 * MIB - 2)
        self.assertEqual(self.post("/log/s1", b"a\n", "2"), 204)
        self.assertEqual(self.post("/log/s1", b"b", "1"), 413)
        self.assertEqual((self.out_dir / "ftms-trace-s1.txt").read_bytes(), b"a\n")

    def test_session_100_is_stored_and_session_101_refused(self):
        for i in range(99):
            (self.out_dir / f"ftms-trace-old{i}.txt").touch()
        self.assertEqual(self.post("/log/s100", b"a\n", "2"), 204)
        self.assertEqual(self.post("/log/s101", b"a\n", "2"), 413)
        self.assertFalse((self.out_dir / "ftms-trace-s101.txt").exists())

    def test_path_outside_log_is_not_found(self):
        self.assertEqual(self.post("/other", b"a\n", "2"), 404)
        self.assertEqual(self.files(), [])

    def test_other_client_neither_writes_nor_blocks_the_tablet(self):
        self.assertEqual(self.post("/log/s2", b"b\n", "2", client=OTHER_CLIENT), 403)
        self.assertEqual(self.post("/other", client=OTHER_CLIENT), 403)
        self.assertEqual(self.post("/log/s1", b"a\n", "2"), 204)
        self.assertEqual(self.files(), ["ftms-trace-s1.txt"])

    def test_body_shorter_than_announced_is_refused_without_a_file(self):
        sock = self.open_unfinished_post(sent=b"ab")
        sock.shutdown(socket.SHUT_WR)
        self.assertEqual(self.status_of(sock), 400)
        self.assertEqual(self.files(), [])

    def test_client_that_stops_sending_is_refused_after_the_timeout(self):
        self.addCleanup(setattr, trace_server.Handler, "timeout", trace_server.Handler.timeout)
        trace_server.Handler.timeout = 0.2
        sock = self.open_unfinished_post()
        self.assertEqual(self.status_of(sock), 400)
        self.assertEqual(self.files(), [])

    def test_fourth_concurrent_write_is_taken_and_fifth_refused(self):
        for _ in range(3):
            self.open_unfinished_post()
        self.wait_for_free_writes(1)
        self.assertEqual(self.post("/log/s2", b"a\n", "2"), 204)
        self.open_unfinished_post()
        self.wait_for_free_writes(0)
        self.assertEqual(self.post("/log/s2", b"a\n", "2"), 503)


if __name__ == "__main__":
    unittest.main()
