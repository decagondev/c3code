# A tracing tool on your own machine (features/trace_export_ui.c, work/trace_local, roadmap 24): what Jaeger takes (the
# command, in the thread); a check when it isn't running says so; "Use it for traces" at its address: the preset set,
# the check says it's ready, and a turn's spans arrive (a stand-in that takes OTLP, as Jaeger does).
OTL=/tmp/c3_t86_otlp.jsonl; rm -f "$OTL"
pkill -f "fake_otlp.py 38877" 2>/dev/null; sleep 0.3
python3 "$ROOT/tests/fake_otlp.py" 38877 "$OTL" > /dev/null 2>&1 & OTPID=$!
sleep 1
fresh <<J
{"current":"l1","tabs":["l1"],"threads":[
 {"uid":"l1","title":"Local tool","folder":"C:\\\\proj","mode":0,"provider":0,"session":"","model":"","created":$(now),"updated":$(now)}]}
J
launch C3CODE_TRACE_EXPORT_MS=1000
sleep 2
palette "traces: run a tracing tool locally"; sleep 1.5; key j; sleep 0.8; key w; sleep 1.5
palette "traces: run a tracing tool locally"; sleep 1.5; key j; sleep 0.8; key c; sleep 4
palette "traces: run a tracing tool locally"; sleep 1.5; key j; sleep 0.8; key u; sleep 1.5
key ctrl+a; typ "http://127.0.0.1:38877"; key Return; sleep 4
composer "traced to the local tool"; sleep 12
shot t86_trace_local
finish
kill $OTPID 2>/dev/null
check "what Jaeger takes: the command, in the thread" 'any(e.get("c3") == "guide" and "cr.jaegertracing.io/jaegertracing/jaeger" in e.get("text","") and "-p 4318:4318" in e.get("text","") for e in log("l1"))'
check "a check when it isn't running: said, with how you'd know it's up" 'any("Nothing answers at http://localhost:4318: is Jaeger started?" in e.get("text","") for e in log("l1"))'
check "use it for traces: the preset set, and it's ready" 'any("Traces go to Jaeger on this machine from now on. Jaeger is running at http://127.0.0.1:38877, ready for traces." in e.get("text","") for e in log("l1")) and j["settings"]["trace_export"]["all"] == {"kind": "collector", "url": "http://127.0.0.1:38877/v1/traces"}'
check "a turn's spans arrive there" 'any(json.loads(l)["spans"] and json.loads(l)["spans"][0]["name"] == "invoke_agent claude" for l in read("'"$OTL"'").splitlines())'
