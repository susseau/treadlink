#!/usr/bin/env python3
"""Tests the /api/ routes of trace_server.py, which pass requests on to TreadLink, over real HTTP.

TreadLink is a fake HTTP server on a free local port. It answers only the requests a test has
programmed; any other request gets 599 and fails the test in tearDown.

Run: python3 tools/tablet-probe/treadlink_proxy_test.py
Cleanup: none needed, the output directory is temporary and both servers, together with the
subprocess of the command line test, stop with each test.
"""
import http.client
import json
import socket
import subprocess
import sys
import tempfile
import threading
import time
import unittest
from collections import namedtuple
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path

PROBE_DIR = Path(__file__).resolve().parent
sys.path.insert(0, str(PROBE_DIR))
import trace_server

PHONE = "127.0.0.1"
OTHER_CLIENT = "127.0.0.2"
STOP = b'{"action":"stop"}'

Reply = namedtuple("Reply", "status body content_type")


class FakeTreadLink(ThreadingHTTPServer):
    def __init__(self):
        super().__init__(("127.0.0.1", 0), FakeTreadLinkHandler)
        self.address = f"127.0.0.1:{self.server_address[1]}"
        self.answers = {}
        self.requests = []
        self.unexpected = []

    def answer(self, method, path, status, body):
        self.answers[(method, path)] = (status, body)


class FakeTreadLinkHandler(BaseHTTPRequestHandler):
    def do_GET(self):
        self.reply()

    def do_POST(self):
        self.reply()

    def reply(self):
        body = self.rfile.read(int(self.headers.get("Content-Length", "0")))
        request = (self.command, self.path, body)
        self.server.requests.append(request)
        answer = self.server.answers.get((self.command, self.path))
        if answer is None:
            self.server.unexpected.append(request)
            answer = (599, b"")
        status, answer_body = answer
        self.send_response(status)
        self.send_header("Content-Type", "application/json")
        self.send_header("Content-Length", str(len(answer_body)))
        self.end_headers()
        self.wfile.write(answer_body)

    def log_message(self, *args):
        pass


def free_port():
    with socket.socket() as sock:
        sock.bind(("127.0.0.1", 0))
        return sock.getsockname()[1]


class TreadLinkProxyTest(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.out_dir = Path(tmp.name)
        self.process = None
        self.treadlink = FakeTreadLink()
        self.start(self.treadlink)
        self.server = trace_server.make_server(self.out_dir, PHONE, 0)
        self.server.treadlink = self.treadlink.address
        self.start(self.server)
        self.port = self.server.server_address[1]

    def tearDown(self):
        if self.process:
            self.process.terminate()
            self.process.wait(timeout=5)
        self.assertEqual(self.treadlink.unexpected, [])

    def start(self, server):
        self.addCleanup(server.server_close)
        self.addCleanup(server.shutdown)
        threading.Thread(target=server.serve_forever, daemon=True).start()

    def get(self, path, client=PHONE):
        return self.exchange("GET", path, client=client)

    def post(self, path, body, client=PHONE):
        return self.exchange("POST", path, body, str(len(body)), client)

    # Announces a body that never comes: a server that refuses by the headers closes the
    # connection, and sending the body into it would race with that
    def announce_post(self, path, content_length, client=PHONE):
        return self.exchange("POST", path, content_length=content_length, client=client)

    def exchange(self, method, path, body=b"", content_length=None, client=PHONE):
        conn = http.client.HTTPConnection("127.0.0.1", self.port, timeout=5,
                                          source_address=(client, 0))
        self.addCleanup(conn.close)
        conn.putrequest(method, path)
        if content_length is not None:
            conn.putheader("Content-Length", content_length)
        conn.endheaders()
        if body:
            conn.send(body)
        response = conn.getresponse()
        return Reply(response.status, response.read(), response.getheader("Content-Type"))

    # A client that announces more bytes than it has sent
    def open_unfinished_post(self, path, content_length, sent=b""):
        sock = socket.create_connection(("127.0.0.1", self.port), timeout=5)
        self.addCleanup(sock.close)
        head = f"POST {path} HTTP/1.1\r\nContent-Length: {content_length}\r\n\r\n"
        sock.sendall(head.encode() + sent)
        return sock

    # The server takes the unfinished requests in its own threads
    def wait_until_no_write_is_free(self):
        deadline = time.monotonic() + 2
        while self.server.free_writes._value != 0 and time.monotonic() < deadline:
            time.sleep(0.02)
        self.assertEqual(self.server.free_writes._value, 0)

    def wait_until_port_answers(self):
        deadline = time.monotonic() + 5
        while time.monotonic() < deadline:
            try:
                socket.create_connection(("127.0.0.1", self.port), timeout=1).close()
                return
            except ConnectionRefusedError:
                time.sleep(0.05)
        self.fail(f"trace_server.py does not listen on port {self.port}")

    def test_status_answer_reaches_the_phone(self):
        self.treadlink.answer("GET", "/api/status", 200, b'{"version":"0.1.32"}')
        self.assertEqual(self.get("/api/status"),
                         Reply(200, b'{"version":"0.1.32"}', "application/json"))

    def test_log_query_is_forwarded(self):
        self.treadlink.answer("GET", "/api/log?after=12", 200, b"[]")
        self.assertEqual(self.get("/api/log?after=12").status, 200)
        self.assertEqual(self.treadlink.requests, [("GET", "/api/log?after=12", b"")])

    def test_control_body_is_forwarded(self):
        body = b'{"action":"set_speed","speed_kmh":2}'
        self.treadlink.answer("POST", "/api/control", 200, b'{"status":"ok"}')
        self.assertEqual(self.post("/api/control", body).status, 200)
        self.assertEqual(self.treadlink.requests, [("POST", "/api/control", body)])

    def test_control_conflict_keeps_its_status_and_body(self):
        self.treadlink.answer("POST", "/api/control", 409, b'{"error":"no_control"}')
        reply = self.post("/api/control", STOP)
        self.assertEqual((reply.status, reply.body), (409, b'{"error":"no_control"}'))
        self.assertEqual(self.treadlink.requests, [("POST", "/api/control", STOP)])

    def test_other_client_cannot_reach_treadlink(self):
        self.assertEqual(self.get("/api/status", client=OTHER_CLIENT).status, 403)
        self.assertEqual(self.announce_post("/api/control", "17", client=OTHER_CLIENT).status, 403)
        self.assertEqual(self.treadlink.requests, [])

    def test_other_api_paths_are_not_forwarded(self):
        self.assertEqual(self.get("/api/config").status, 404)
        self.assertEqual(self.get("/api/log?after=x").status, 404)
        self.assertEqual(self.announce_post("/api/ota", "2").status, 404)
        self.assertEqual(self.get("/api/control").status, 404)
        self.assertEqual(self.treadlink.requests, [])

    def test_control_body_of_127_bytes_passes_and_128_is_refused(self):
        self.treadlink.answer("POST", "/api/control", 200, b'{"status":"ok"}')
        longest = STOP.ljust(127)
        self.assertEqual(self.post("/api/control", longest).status, 200)
        self.assertEqual(self.announce_post("/api/control", "128").status, 413)
        self.assertEqual(self.treadlink.requests, [("POST", "/api/control", longest)])

    def test_control_without_length_is_refused(self):
        self.assertEqual(self.announce_post("/api/control", None).status, 411)
        self.assertEqual(self.treadlink.requests, [])

    def test_short_control_body_is_not_forwarded(self):
        sock = self.open_unfinished_post("/api/control", 40, sent=b'{"action":')
        sock.shutdown(socket.SHUT_WR)
        self.assertEqual(int(sock.recv(64).split()[1]), 400)
        self.assertEqual(self.treadlink.requests, [])

    def test_silent_treadlink_gives_502_with_a_reason(self):
        port = free_port()
        self.server.treadlink = f"127.0.0.1:{port}"
        reply = self.get("/api/status")
        self.assertEqual(reply.status, 502)
        answer = json.loads(reply.body)
        self.assertEqual(answer["error"], "treadlink_unreachable")
        reason = f"TreadLink (127.0.0.1:{port}) nie odpowiada na GET /api/status:"
        self.assertEqual(answer["msg"][:len(reason)], reason)

    def test_control_passes_while_all_trace_writes_are_taken(self):
        self.treadlink.answer("POST", "/api/control", 200, b'{"status":"ok"}')
        for _ in range(4):
            self.open_unfinished_post("/log/s1", 10)
        self.wait_until_no_write_is_free()
        self.assertEqual(self.post("/api/control", STOP).status, 200)

    def test_command_line_takes_the_treadlink_address(self):
        self.treadlink.answer("GET", "/api/status", 200, b'{"version":"0.1.32"}')
        self.port = free_port()
        self.process = subprocess.Popen(
            [sys.executable, str(PROBE_DIR / "trace_server.py"), str(self.out_dir), PHONE,
             str(self.port), self.treadlink.address])
        self.wait_until_port_answers()
        self.assertEqual(self.get("/api/status").status, 200)
        self.assertEqual(self.treadlink.requests, [("GET", "/api/status", b"")])

    def test_default_treadlink_address(self):
        server = trace_server.make_server(self.out_dir, PHONE, 0)
        self.addCleanup(server.server_close)
        self.assertEqual(server.treadlink, "tread.local")

    def test_pages_are_still_served(self):
        self.assertEqual(self.get("/ftms-trace.html", client=OTHER_CLIENT).status, 200)


if __name__ == "__main__":
    unittest.main()
