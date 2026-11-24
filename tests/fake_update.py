"""A stand-in release server: GET /latest is a feed (version 9.9, its SHA-256), GET /c3code.exe the program; GETs are
logged. fake_update.py PORT LOG EXE"""
import hashlib, json, sys
from http.server import BaseHTTPRequestHandler, HTTPServer
PORT, LOG, EXE = int(sys.argv[1]), sys.argv[2], sys.argv[3]
DATA = open(EXE, "rb").read()
class H(BaseHTTPRequestHandler):
    def do_GET(self):
        with open(LOG, "a") as f: f.write(self.path + " " + self.headers.get("User-Agent", "") + "\n")
        if self.path == "/latest":
            body = json.dumps({"version": "9.9", "url": "http://127.0.0.1:%d/c3code.exe" % PORT, "notes": "Big news.", "sha256": hashlib.sha256(DATA).hexdigest()}).encode()
            ctype = "application/json"
        elif self.path == "/c3code.exe": body, ctype = DATA, "application/octet-stream"
        else: self.send_response(404); self.end_headers(); return
        self.send_response(200); self.send_header("Content-Type", ctype); self.send_header("Content-Length", str(len(body))); self.end_headers(); self.wfile.write(body)
    def log_message(self, *a): pass
HTTPServer(("127.0.0.1", PORT), H).serve_forever()
