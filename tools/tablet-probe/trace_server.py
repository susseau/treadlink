#!/usr/bin/env python3
"""Serves the probe pages and appends lines POSTed to /log/<session> to a file.

Usage: trace_server.py <output-dir> [port]
"""
import re
import sys
from functools import partial
from http.server import SimpleHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path

PAGES = Path(__file__).resolve().parent


class Handler(SimpleHTTPRequestHandler):
    out_dir: Path

    def do_POST(self):
        match = re.fullmatch(r"/log/([0-9A-Za-z-]{1,40})", self.path)
        if not match:
            self.send_error(404)
            return
        body = self.rfile.read(int(self.headers.get("Content-Length", 0)))
        with open(self.out_dir / f"ftms-trace-{match.group(1)}.txt", "ab") as out:
            out.write(body)
        self.send_response(204)
        self.end_headers()

    def log_message(self, *args):
        pass


def main():
    Handler.out_dir = Path(sys.argv[1])
    Handler.out_dir.mkdir(parents=True, exist_ok=True)
    port = int(sys.argv[2]) if len(sys.argv) > 2 else 8000
    handler = partial(Handler, directory=str(PAGES))
    ThreadingHTTPServer(("0.0.0.0", port), handler).serve_forever()


if __name__ == "__main__":
    main()
