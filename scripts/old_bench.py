#!/usr/bin/env python3
"""Stand in for a LunaLux Bench from before the node service (v0.2.4).

    python3 scripts/old_bench.py --port 7950 --version v0.2.4

What a v0.2.4 Bench looks like on the loopback port the settings file gives
Bench, measured against the real one (OBS-08): it answers every request, and
answers a route it does not have — `/node-service/v1/attach` among them —
with a plain-text `404 not found` rather than the node service's JSON.
`GET /api/status` carries the running build's version, which every Bench
has served since R-02. That is all the OBS plugin can see of it, so it is
all this does. Test equipment; never shipped.
"""

import argparse
import http.server
import json


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--port", type=int, required=True)
    parser.add_argument("--version", default="v0.2.4")
    args = parser.parse_args()

    class Handler(http.server.BaseHTTPRequestHandler):
        def answer(self):
            if self.command == "GET" and self.path == "/api/status":
                status, body = 200, json.dumps({"version": args.version})
            else:
                status, body = 404, "not found"
            payload = body.encode()
            self.send_response(status)
            self.send_header("Content-Length", str(len(payload)))
            self.send_header("Connection", "close")
            self.end_headers()
            self.wfile.write(payload)

        do_GET = answer
        do_POST = answer

        def log_message(self, *_):
            pass

    http.server.ThreadingHTTPServer(("127.0.0.1", args.port), Handler).serve_forever()


if __name__ == "__main__":
    main()
