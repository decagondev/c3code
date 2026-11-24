"""A stand-in push service (ntfy / Telegram): logs every POST as one JSON line. fake_push.py PORT LOG"""
import json, sys
from http.server import BaseHTTPRequestHandler, HTTPServer
PORT, LOG = int(sys.argv[1]), sys.argv[2]
class H(BaseHTTPRequestHandler):
    def do_POST(self):
        n = int(self.headers.get("Content-Length", 0) or 0)
        body = self.rfile.read(n).decode("utf-8", "replace")
        with open(LOG, "a") as f:
            f.write(json.dumps({"path": self.path, "title": self.headers.get("Title", ""), "tags": self.headers.get("Tags", ""), "body": body}) + "\n")
        self.send_response(200); self.send_header("Content-Type", "application/json"); self.end_headers(); self.wfile.write(b'{"ok":true}')
    def log_message(self, *a): pass
HTTPServer(("127.0.0.1", PORT), H).serve_forever()
