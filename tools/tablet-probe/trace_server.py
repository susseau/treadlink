#!/usr/bin/env python3
"""Serves the probe pages and appends lines POSTed to /log/<session> to a file.

Usage: trace_server.py <output-dir> [port]
"""
import ipaddress
import re
import sys
from functools import partial
from http.server import SimpleHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path

PAGES = Path(__file__).resolve().parent
MAX_BODY_BYTES = 1 << 20
MAX_FILE_BYTES = 64 << 20
MAX_SESSIONS = 100


class Handler(SimpleHTTPRequestHandler):
    out_dir: Path

    def do_POST(self):
        # The tablet posts from the home network; nothing outside it may write here
        if not ipaddress.ip_address(self.client_address[0]).is_private:
            self.send_error(403)
            return
        match = re.fullmatch(r"/log/([0-9A-Za-z-]{1,40})", self.path)
        if not match:
            self.send_error(404)
            return
        length = self.headers.get("Content-Length", "")
        if not length.isascii() or not length.isdigit():
            self.send_error(411)
            return
        out_path = self.out_dir / f"ftms-trace-{match.group(1)}.txt"
        if int(length) > MAX_BODY_BYTES or not self.has_room(out_path, int(length)):
            self.send_error(413)
            return
        body = self.rfile.read(int(length))
        with open(out_path, "ab") as out:
            out.write(body)
        self.send_response(204)
        self.end_headers()

    def has_room(self, out_path, length):
        if out_path.exists():
            return out_path.stat().st_size + length <= MAX_FILE_BYTES
        return len(list(self.out_dir.glob("ftms-trace-*.txt"))) < MAX_SESSIONS

    def log_message(self, *args):
        pass


def make_server(out_dir, port):
    out_dir.mkdir(parents=True, exist_ok=True)
    handler = partial(type("TraceHandler", (Handler,), {"out_dir": out_dir}), directory=str(PAGES))
    return ThreadingHTTPServer(("0.0.0.0", port), handler)


def main():
    port = int(sys.argv[2]) if len(sys.argv) > 2 else 8000
    make_server(Path(sys.argv[1]), port).serve_forever()


if __name__ == "__main__":
    main()
