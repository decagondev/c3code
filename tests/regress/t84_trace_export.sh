# Trace export (features/trace_export_ui.c, work/trace_export, roadmap 22a), against a stand-in OTLP receiver that decodes
# what it gets as OTLP protobuf: a collector for everything (its headers), the test trace and its answer, a turn sent on
# its own; offline, the turn waits on disk and goes when the receiver is back; a project of its own on Langfuse (your own
# server: its path, Basic auth from the keys, the session); the keys kept sealed, never plain.
OTL=/tmp/c3_t84_otlp.jsonl; rm -f "$OTL"
pkill -f "fake_otlp.py 38875" 2>/dev/null; sleep 0.3
python3 "$ROOT/tests/fake_otlp.py" 38875 "$OTL" > /dev/null 2>&1 & OTPID=$!
mkdir -p "$W/proj2"
sleep 1
fresh <<J
{"current":"e1","tabs":["e1","e2"],"threads":[
 {"uid":"e1","title":"Everything","folder":"C:\\\\proj","mode":0,"provider":0,"session":"","model":"","created":$(now),"updated":$(now)},
 {"uid":"e2","title":"Own project","folder":"C:\\\\proj2","mode":0,"provider":0,"session":"","model":"","created":$(now),"updated":$(now)}]}
J
launch C3CODE_TRACE_EXPORT_MS=1000
sleep 2
palette "traces: send them to"; sleep 1.5; key c; sleep 1.5
key ctrl+a; typ "http://127.0.0.1:38875"; key Return; sleep 1
typ "x-team: c3"; key Return; sleep 1
key Return; sleep 1.5
palette "traces: send them to"; sleep 1.5; key t; sleep 5
typ "the first exported message"; key Return; sleep 10
kill $OTPID 2>/dev/null; sleep 0.5
typ "sent while it was down"; key Return; sleep 10
python3 "$ROOT/tests/fake_otlp.py" 38875 "$OTL" > /dev/null 2>&1 & OTPID=$!
sleep 12
key ctrl+Tab; sleep 1
palette "traces: send them to"; sleep 1.5; key p; sleep 1.5; key f; sleep 0.8; key o; sleep 1.5
key ctrl+a; typ "http://127.0.0.1:38875"; key Return; sleep 1
key ctrl+a; typ "pk-lf-test"; key Return; sleep 1
typ "sk-lf-test"; key Return; sleep 1.5
typ "a project of its own"; key Return; sleep 12
shot t84_trace_export
finish
kill $OTPID 2>/dev/null
OK="import base64; R=[json.loads(l) for l in read('$OTL').splitlines() if l.strip()]; S=lambda r: r['spans'][0] if r['spans'] else {}"
check "the test trace: it arrived, said in the thread; the collector got it with its headers" 'exec("'"$OK"'", globals()) or (any(S(r).get("name") == "invoke_agent c3code" and r["headers"].get("x-team") == "c3" and r["path"] == "/v1/traces" and not r["bad"] for r in R) and any("It arrived: the collector at http://127.0.0.1:38875 took the test trace" in e.get("text","") for e in log("e1")))'
check "a turn sent on its own, as OTLP protobuf: the agent span and its tool step" 'exec("'"$OK"'", globals()) or any(S(r).get("name") == "invoke_agent claude" and S(r)["attrs"].get("c3code.thread.id") == "e1" and any(s["name"] == "execute_tool Read" and s["parent"] == S(r)["span_id"] for s in r["spans"]) and r["resource"]["service.name"] == "c3code" for r in R)'
check "offline: the turn waited on disk, and went when the receiver was back" 'exec("'"$OK"'", globals()) or sum(1 for r in R for s in r["spans"] if s["name"] == "invoke_agent claude" and s["attrs"].get("c3code.thread.id") == "e1") == 2'
check "a project of its own on Langfuse: its path, Basic auth from the keys, the session" 'exec("'"$OK"'", globals()) or any(r["path"] == "/api/public/otel/v1/traces" and r["headers"].get("authorization") == "Basic " + base64.b64encode(b"pk-lf-test:sk-lf-test").decode() and r["headers"].get("x-langfuse-ingestion-version") == "4" and S(r).get("attrs", {}).get("c3code.thread.id") == "e2" and S(r)["attrs"].get("session.id") for r in R)'
check "the settings kept: the collector for everything, the project on Langfuse, its key sealed, never plain" 'j["settings"]["trace_export"]["all"]["kind"] == "collector" and j["settings"]["trace_export"]["projects"][0]["folder"].lower().endswith("proj2") and j["settings"]["trace_export"]["projects"][0]["kind"] == "langfuse" and len(j["settings"]["trace_export"]["projects"][0]["sealed"]) > 40 and "sk-lf-test" not in read(APP + "/index.json")'
