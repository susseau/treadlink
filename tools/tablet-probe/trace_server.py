#!/usr/bin/env python3
"""Serves the probe pages and appends lines the tablet POSTs to /log/<session> to a file.

Requests under /api/ go on to TreadLink, by default tread.local.

Usage: trace_server.py <output-dir> <tablet-ip> [port] [treadlink-host]
"""
import ipaddress
import json
import re
import sys
import threading
from functools import partial
from http.server import SimpleHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path

from treadlink_proxy import (MAX_CONTROL_BYTES, ProxyReply, ProxyRequest, TreadLinkUnreachable,
                             forward, is_allowed)

PAGES = Path(__file__).resolve().parent
API_PREFIX = "/api/"
DEFAULT_TREADLINK = "tread.local"
SESSION_PATH = re.compile(r"/log/([0-9A-Za-z-]{1,40})")
MAX_BODY_BYTES = 1 << 20
MAX_TOTAL_BYTES = 256 << 20
MAX_SESSIONS = 100
MAX_CONCURRENT_WRITES = 4
BODY_TIMEOUT_S = 10


class TraceServer(ThreadingHTTPServer):
    def __init__(self, out_dir, tablet, port, handler):
        super().__init__(("0.0.0.0", port), handler)
        self.out_dir = out_dir
        # The only address that may write and reach TreadLink
        self.tablet = ipaddress.ip_address(tablet)
        self.treadlink = DEFAULT_TREADLINK
        self.lock = threading.Lock()
        self.free_writes = threading.BoundedSemaphore(MAX_CONCURRENT_WRITES)

    # A client that hangs up before the answer is not worth a traceback
    def handle_error(self, request, client_address):
        if not isinstance(sys.exc_info()[1], ConnectionError):
            super().handle_error(request, client_address)

    # False when the trace directory is full
    def store(self, session, body):
        out_path = self.out_dir / f"ftms-trace-{session}.txt"
        with self.lock:
            traces = list(self.out_dir.glob("ftms-trace-*.txt"))
            if not out_path.exists() and len(traces) >= MAX_SESSIONS:
                return False
            if sum(trace.stat().st_size for trace in traces) + len(body) > MAX_TOTAL_BYTES:
                return False
            with open(out_path, "ab") as out:
                out.write(body)
        return True


class Handler(SimpleHTTPRequestHandler):
    # Socket timeout: a client that stops sending frees its thread
    timeout = BODY_TIMEOUT_S

    def do_GET(self):
        if self.path.startswith(API_PREFIX):
            self.pass_to_treadlink()
        else:
            super().do_GET()

    def do_POST(self):
        # Outside free_writes: Stop must not wait for a trace write
        if self.path.startswith(API_PREFIX):
            self.pass_to_treadlink()
        else:
            self.receive_trace()

    def pass_to_treadlink(self):
        status = self.api_refusal()
        if status:
            self.refuse(status)
            return
        body = self.read_body() if self.command == "POST" else b""
        if body is None:
            self.refuse(400)
            return
        try:
            reply = forward(self.server.treadlink, ProxyRequest(self.command, self.path, body))
        except TreadLinkUnreachable as error:
            answer = {"error": "treadlink_unreachable", "msg": str(error)}
            reply = ProxyReply(502, json.dumps(answer).encode())
        self.send_json(reply)

    def api_refusal(self):
        status = self.address_refusal()
        if status:
            return status
        if not is_allowed(self.command, self.path):
            return 404
        return self.length_refusal(MAX_CONTROL_BYTES) if self.command == "POST" else None

    def send_json(self, reply):
        self.send_response(reply.status)
        self.send_header("Content-Type", "application/json")
        self.send_header("Content-Length", str(len(reply.body)))
        self.end_headers()
        self.wfile.write(reply.body)

    def refuse(self, status):
        self.close_connection = True
        self.send_error(status)

    def receive_trace(self):
        if not self.server.free_writes.acquire(blocking=False):
            self.send_error(503)
            return
        try:
            status = self.append_trace()
        finally:
            self.server.free_writes.release()
        if status == 204:
            self.send_response(204)
            self.end_headers()
        else:
            self.refuse(status)

    def append_trace(self):
        status = self.refusal()
        if status:
            return status
        body = self.read_body()
        if body is None:
            return 400
        session = SESSION_PATH.fullmatch(self.path).group(1)
        return 204 if self.server.store(session, body) else 413

    # HTTP status that refuses the request before its body is read; None when it may write
    def refusal(self):
        status = self.address_refusal()
        if status:
            return status
        if not SESSION_PATH.fullmatch(self.path):
            return 404
        return self.length_refusal(MAX_BODY_BYTES)

    def address_refusal(self):
        if ipaddress.ip_address(self.client_address[0]) != self.server.tablet:
            return 403
        return None

    def length_refusal(self, max_bytes):
        length = self.headers.get("Content-Length", "")
        if not length.isascii() or not length.isdigit():
            return 411
        if int(length) > max_bytes:
            return 413
        return None

    # None when the client sent less than it announced
    def read_body(self):
        length = int(self.headers["Content-Length"])
        try:
            body = self.rfile.read(length)
        except TimeoutError:
            return None
        return body if len(body) == length else None

    def log_message(self, *args):
        pass


def make_server(out_dir, tablet, port):
    out_dir.mkdir(parents=True, exist_ok=True)
    return TraceServer(out_dir, tablet, port, partial(Handler, directory=str(PAGES)))


def main():
    if len(sys.argv) < 3:
        sys.exit(__doc__)
    port = int(sys.argv[3]) if len(sys.argv) > 3 else 8000
    server = make_server(Path(sys.argv[1]), sys.argv[2], port)
    if len(sys.argv) > 4:
        server.treadlink = sys.argv[4]
    server.serve_forever()


if __name__ == "__main__":
    main()
