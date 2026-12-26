#!/usr/bin/env python3
"""Serves the probe pages and appends lines POSTed to /log/<session> to a file.

Usage: trace_server.py <output-dir> [port]
"""
import ipaddress
import re
import sys
import threading
from functools import partial
from http.server import SimpleHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path

PAGES = Path(__file__).resolve().parent
SESSION_PATH = re.compile(r"/log/([0-9A-Za-z-]{1,40})")
MAX_BODY_BYTES = 1 << 20
MAX_TOTAL_BYTES = 256 << 20
MAX_SESSIONS = 100
MAX_CONCURRENT_WRITES = 4
BODY_TIMEOUT_S = 10


class TraceServer(ThreadingHTTPServer):
    def __init__(self, out_dir, port, handler):
        super().__init__(("0.0.0.0", port), handler)
        self.out_dir = out_dir
        self.lock = threading.Lock()
        self.free_writes = threading.BoundedSemaphore(MAX_CONCURRENT_WRITES)
        self.writer = None

    # The first client that writes is the tablet; until a restart nobody else may write
    def is_writer(self, address):
        with self.lock:
            if self.writer is None:
                self.writer = address
            return self.writer == address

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

    def do_POST(self):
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
            self.close_connection = True
            self.send_error(status)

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
        address = ipaddress.ip_address(self.client_address[0])
        if not address.is_private or not self.server.is_writer(address):
            return 403
        if not SESSION_PATH.fullmatch(self.path):
            return 404
        length = self.headers.get("Content-Length", "")
        if not length.isascii() or not length.isdigit():
            return 411
        if int(length) > MAX_BODY_BYTES:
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


def make_server(out_dir, port):
    out_dir.mkdir(parents=True, exist_ok=True)
    return TraceServer(out_dir, port, partial(Handler, directory=str(PAGES)))


def main():
    port = int(sys.argv[2]) if len(sys.argv) > 2 else 8000
    make_server(Path(sys.argv[1]), port).serve_forever()


if __name__ == "__main__":
    main()
