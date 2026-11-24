#!/usr/bin/env python3
"""A stand-in for Linear's GraphQL API, for c3code's tests: the operations c3code uses, a personal key check, and a log
of every change (issueUpdate, attachmentCreate, commentCreate, issueCreate) in LOG.  fake_linear.py PORT LOG [KEY]"""
import json, sys
from http.server import BaseHTTPRequestHandler, HTTPServer
PORT, LOG = int(sys.argv[1]), sys.argv[2]
KEY = sys.argv[3] if len(sys.argv) > 3 else "lin_api_testkey"
STATES = [{"id": "s-backlog", "name": "Backlog", "type": "backlog"}, {"id": "s-todo", "name": "Todo", "type": "unstarted"},
          {"id": "s-prog", "name": "In Progress", "type": "started"}, {"id": "s-rev", "name": "In Review", "type": "started"},
          {"id": "s-done", "name": "Done", "type": "completed"}]
ISSUES = {"ENG-42": {"id": "uuid-42", "identifier": "ENG-42", "title": "Validate the PORT setting", "url": "https://linear.app/acme/issue/ENG-42",
                     "description": "The server crashes when PORT isn't a number. Reject bad values with a clear message.",
                     "state": {"name": "Todo", "type": "unstarted"}, "team": {"key": "ENG"}},
          "ENG-43": {"id": "uuid-43", "identifier": "ENG-43", "title": "Log the port on start", "url": "https://linear.app/acme/issue/ENG-43",
                     "description": "One line at start-up with the port.", "state": {"name": "Backlog", "type": "backlog"}, "team": {"key": "ENG"}}}
COMMENTS = {"ENG-42": [{"body": "Seen in production twice this week.", "user": {"name": "Dana"}}]}
def log(entry):
    with open(LOG, "a") as f: f.write(json.dumps(entry) + "\n")
def by_id(i):
    for k, v in ISSUES.items():
        if i in (k, v["id"]): return v
class H(BaseHTTPRequestHandler):
    def log_message(self, *a): pass
    def do_POST(self):
        body = json.loads(self.rfile.read(int(self.headers.get("Content-Length", 0))) or b"{}")
        q, v = body.get("query", ""), body.get("variables", {}) or {}
        if self.headers.get("Authorization") != KEY:
            return self.send(401, {"errors": [{"message": "Authentication required"}]})
        if "issueUpdate" in q:
            st = next(s for s in STATES if s["id"] == v["s"]); iss = by_id(v["id"]); iss["state"] = {"name": st["name"], "type": st["type"]}
            log({"op": "move", "issue": iss["identifier"], "state": st["name"]}); return self.send(200, {"data": {"issueUpdate": {"success": True}}})
        if "attachmentCreate" in q:
            log({"op": "attach", "issue": by_id(v["id"])["identifier"], "url": v["a"], "title": v.get("b")}); return self.send(200, {"data": {"attachmentCreate": {"success": True}}})
        if "commentCreate" in q:
            log({"op": "comment", "issue": by_id(v["id"])["identifier"], "body": v["a"]}); return self.send(200, {"data": {"commentCreate": {"success": True}}})
        if "issueCreate" in q:
            n = 100 + len([k for k in ISSUES]); ident = "ENG-%d" % n
            ISSUES[ident] = {"id": "uuid-%d" % n, "identifier": ident, "title": v["ti"], "description": v.get("d", ""), "url": "https://linear.app/acme/issue/" + ident,
                             "state": {"name": "Todo", "type": "unstarted"}, "team": {"key": "ENG"}}
            log({"op": "create", "issue": ident, "title": v["ti"], "description": v.get("d", "")})
            return self.send(200, {"data": {"issueCreate": {"success": True, "issue": {"identifier": ident, "url": ISSUES[ident]["url"]}}}})
        if "teams(" in q:
            return self.send(200, {"data": {"teams": {"nodes": [{"id": "team-eng"}] if v.get("k") == "ENG" else []}}})
        if "issue(id" in q:
            iss = by_id(v["id"])
            if not iss: return self.send(200, {"data": {"issue": None}})
            full = dict(iss); full["team"] = {"id": "team-eng", "key": "ENG", "states": {"nodes": STATES}}
            full["comments"] = {"nodes": COMMENTS.get(iss["identifier"], [])}
            full["children"] = {"nodes": [{"identifier": "ENG-50", "title": "Reject non-numbers", "state": {"type": "unstarted"}},
                                          {"identifier": "ENG-51", "title": "Reject out-of-range ports", "state": {"type": "completed"}}] if iss["identifier"] == "ENG-42" else []}
            full["inverseRelations"] = {"nodes": [{"type": "blocks", "issue": {"identifier": "ENG-42", "state": ISSUES["ENG-42"]["state"]}}] if iss["identifier"] == "ENG-43" else []}
            return self.send(200, {"data": {"issue": full}})
        if "assignedIssues" in q:
            return self.send(200, {"data": {"viewer": {"assignedIssues": {"nodes": [i for i in ISSUES.values() if i["state"]["type"] not in ("completed", "canceled")]}}}})
        if "issues(" in q:
            return self.send(200, {"data": {"issues": {"nodes": [i for i in ISSUES.values() if i["team"]["key"] == v.get("k")]}}})
        if "viewer" in q:
            return self.send(200, {"data": {"viewer": {"name": "Test User", "email": "test@example.com"}}})
        self.send(400, {"errors": [{"message": "unknown query"}]})
    def send(self, code, obj):
        b = json.dumps(obj).encode(); self.send_response(code); self.send_header("Content-Type", "application/json")
        self.send_header("Content-Length", str(len(b))); self.end_headers(); self.wfile.write(b)
HTTPServer(("127.0.0.1", PORT), H).serve_forever()
