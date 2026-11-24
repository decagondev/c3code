# The trace viewer (features/trace_viewer.c, work/trace_view, roadmap 23a): the turns recorded (two seeded on an earlier
# day, one run now) newest first with their timelines; only what failed; one agent; the CSV of what's shown.
mkdir -p "$W/proj2" "$APP/traces"
fresh <<J
{"current":"v1","tabs":["v1"],"threads":[
 {"uid":"v1","title":"Viewed","folder":"C:\\\\proj","mode":0,"provider":0,"session":"","model":"","created":$(now),"updated":$(now)}]}
J
mkdir -p "$APP/traces"
python3 - "$APP/traces/2026-11-20.jsonl" <<'PY'
import json, sys, os
def turn(agent, prov, project, start, dur, steps, failed, err, tin, tout, cost):
    tid = os.urandom(16).hex(); sid = os.urandom(8).hex()
    A = lambda k, v: {"key": k, "value": {"stringValue": v}}
    I = lambda k, v: {"key": k, "value": {"intValue": str(v)}}
    top = {"traceId": tid, "spanId": sid, "name": "invoke_agent " + agent, "kind": 1, "startTimeUnixNano": str(start * 10**6), "endTimeUnixNano": str((start + dur) * 10**6),
           "status": {"code": 2, "message": err} if failed else {"code": 1},
           "attributes": [A("gen_ai.operation.name", "invoke_agent"), A("gen_ai.agent.name", agent), A("gen_ai.provider.name", prov), A("gen_ai.request.model", "m-" + agent),
                          I("gen_ai.usage.input_tokens", tin), I("gen_ai.usage.output_tokens", tout), {"key": "c3code.cost.usd", "value": {"doubleValue": cost}},
                          A("c3code.thread.id", "old"), A("c3code.project", project)] + ([A("error.type", err)] if failed else [])}
    spans = [top]
    for i, (name, s0, d, f) in enumerate(steps):
        spans.append({"traceId": tid, "spanId": os.urandom(8).hex(), "parentSpanId": sid, "name": "execute_tool " + name, "kind": 1,
                      "startTimeUnixNano": str((start + s0) * 10**6), "endTimeUnixNano": str((start + s0 + d) * 10**6), "status": {"code": 2 if f else 1},
                      "attributes": [A("gen_ai.operation.name", "execute_tool"), A("gen_ai.tool.name", name), A("c3code.tool.kind", "command")]})
    return json.dumps({"resourceSpans": [{"resource": {"attributes": [A("service.name", "c3code")]}, "scopeSpans": [{"scope": {"name": "c3code"}, "spans": spans}]}]})
day = 1795392000000 - 2 * 86400000   # 2026-11-20 00:00 UTC
with open(sys.argv[1], "w") as f:
    f.write(turn("codex", "openai", "C:\\proj", day + 3600000, 9000, [("command", 1000, 4000, True)], True, "interrupted", 500, 50, 0) + "\n")
    f.write(turn("claude", "anthropic", "C:\\proj2", day + 7200000, 6000, [("Read", 500, 300, False), ("Edit", 2000, 700, False)], False, "", 2000, 400, 0.05) + "\n")
PY
launch
sleep 2; composer "a traced turn"; sleep 10
palette "traces: open the viewer"; sleep 4
shot t85_viewer
key f; sleep 1
shot t85_failed
palette "traces: export the turns shown as csv"; sleep 3
key ctrl+a; typ 'C:\proj\failed.csv'; key Return; sleep 2
palette "traces: open the viewer"; sleep 3
key f; sleep 0.5; key a; sleep 1
palette "traces: export the turns shown as csv"; sleep 3
key ctrl+a; typ 'C:\proj\claude.csv'; key Return; sleep 2
finish
check "only what failed: the Codex turn that was interrupted" 'len(read(W + "/proj/failed.csv").strip().splitlines()) == 2 and ",codex,\"m-codex\",\"C:\\proj\",old,9.000,500,50,0.0000,1,1,yes,\"interrupted\"" in read(W + "/proj/failed.csv")'
check "one agent (Claude, the newest's): the turn run now and the earlier one, newest first" 'len(read(W + "/proj/claude.csv").strip().splitlines()) == 3 and read(W + "/proj/claude.csv").splitlines()[1].split(",")[4] == "v1" and ",claude,\"m-claude\",\"C:\\proj2\",old,6.000,2000,400,0.0500,2,0,no," in read(W + "/proj/claude.csv")'
