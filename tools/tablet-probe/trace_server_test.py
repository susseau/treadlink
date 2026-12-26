#!/usr/bin/env python3
"""Tests the POST /log/<session> limits of trace_server.py over real HTTP on a free local port.

Run: python3 tools/tablet-probe/trace_server_test.py
Cleanup: none needed, the output directory is temporary and the server stops with each test.
"""
import http.client
import sys
import tempfile
import threading
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import trace_server


class TraceServerTest(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.out_dir = Path(tmp.name)
        self.server = trace_server.make_server(self.out_dir, 0)
        self.addCleanup(self.server.server_close)
        self.addCleanup(self.server.shutdown)
        threading.Thread(target=self.server.serve_forever, daemon=True).start()

    def post(self, path, body=b"", content_length=None):
        conn = http.client.HTTPConnection("127.0.0.1", self.server.server_address[1], timeout=5)
        self.addCleanup(conn.close)
        conn.putrequest("POST", path)
        if content_length is not None:
            conn.putheader("Content-Length", content_length)
        conn.endheaders()
        conn.send(body)
        return conn.getresponse().status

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

    def test_body_over_the_limit_is_refused_without_a_file(self):
        too_long = str(trace_server.MAX_BODY_BYTES + 1)
        self.assertEqual(self.post("/log/s1", content_length=too_long), 413)
        self.assertEqual(self.files(), [])

    def test_full_session_file_takes_no_more(self):
        path = self.out_dir / "ftms-trace-s1.txt"
        with open(path, "wb") as out:
            out.truncate(trace_server.MAX_FILE_BYTES)
        self.assertEqual(self.post("/log/s1", b"a\n", "2"), 413)
        self.assertEqual(path.stat().st_size, trace_server.MAX_FILE_BYTES)

    def test_session_over_the_count_limit_is_refused(self):
        for i in range(trace_server.MAX_SESSIONS):
            (self.out_dir / f"ftms-trace-old{i}.txt").touch()
        self.assertEqual(self.post("/log/new", b"a\n", "2"), 413)
        self.assertFalse((self.out_dir / "ftms-trace-new.txt").exists())

    def test_path_outside_log_is_not_found(self):
        self.assertEqual(self.post("/other", b"a\n", "2"), 404)
        self.assertEqual(self.files(), [])


if __name__ == "__main__":
    unittest.main()
