"""A stand-in OTLP/HTTP receiver (Langfuse, LangSmith or a collector) for c3code's tests:
python3 fake_otlp.py <port> <log> [--fail N] [--status S] [--need HEADER:VALUE] [--reject N]
Each POST is decoded as an OTLP ExportTraceServiceRequest (protobuf, as c3code sends it) and logged as a JSON line:
{"path", "headers", "spans": [{"name", "trace_id", "span_id", "parent", "attrs", "status"}], "resource", "bad"}.
--fail N: the first N requests get 503. --status S: every answer is S. --need: a header that must be there (else 401).
--reject N: a 200 that says N spans were rejected (partial success). --get PATH: a GET there answers 200 (a health check);
any other GET, 404."""
import json, sys, http.server, base64

port, log = int(sys.argv[1]), sys.argv[2]
args = sys.argv[3:]
opt = {}
for i in range(0, len(args) - 1, 2):
    opt[args[i]] = args[i + 1]
fail = int(opt.get("--fail", "0"))
try:
    from opentelemetry.proto.collector.trace.v1 import trace_service_pb2
except Exception:
    trace_service_pb2 = None


def value(v):
    k = v.WhichOneof("value")
    if k == "array_value":
        return [value(x) for x in v.array_value.values]
    return getattr(v, k) if k else None


class H(http.server.BaseHTTPRequestHandler):
    def do_POST(self):
        global fail
        n = int(self.headers.get("Content-Length", "0"))
        body = self.rfile.read(n)
        rec = {"path": self.path, "headers": {k.lower(): v for k, v in self.headers.items()}, "spans": [], "bad": False}
        status = int(opt.get("--status", "200"))
        need = opt.get("--need")
        if need:
            hk, hv = need.split(":", 1)
            if self.headers.get(hk) != hv:
                status = 401
        if fail > 0:
            fail -= 1
            status = 503
        try:
            req = trace_service_pb2.ExportTraceServiceRequest()
            req.ParseFromString(body)
            for rs in req.resource_spans:
                rec["resource"] = {a.key: value(a.value) for a in rs.resource.attributes}
                for ss in rs.scope_spans:
                    rec["scope"] = ss.scope.name
                    for s in ss.spans:
                        rec["spans"].append({"name": s.name, "trace_id": s.trace_id.hex(), "span_id": s.span_id.hex(), "parent": s.parent_span_id.hex(),
                                             "kind": s.kind, "start": s.start_time_unix_nano, "end": s.end_time_unix_nano,
                                             "attrs": {a.key: value(a.value) for a in s.attributes}, "status": s.status.code, "message": s.status.message})
        except Exception as e:
            rec["bad"] = str(e)
        rec["answered"] = status
        with open(log, "a") as f:
            f.write(json.dumps(rec) + "\n")
        out = b""
        if status == 200 and "--reject" in opt:
            from opentelemetry.proto.collector.trace.v1 import trace_service_pb2 as t
            r = t.ExportTraceServiceResponse()
            r.partial_success.rejected_spans = int(opt["--reject"])
            r.partial_success.error_message = "spans too old"
            out = r.SerializeToString()
        self.send_response(status)
        self.send_header("Content-Type", "application/x-protobuf")
        self.send_header("Content-Length", str(len(out)))
        self.end_headers()
        self.wfile.write(out)

    def do_GET(self):
        ok = self.path.split("?")[0] == opt.get("--get")
        out = b'{"status":"OK"}' if ok else b"not here"
        self.send_response(200 if ok else 404)
        self.send_header("Content-Length", str(len(out)))
        self.end_headers()
        self.wfile.write(out)

    def log_message(self, *a):
        pass


http.server.HTTPServer(("127.0.0.1", port), H).serve_forever()
