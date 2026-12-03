# Codex's subagents, when you turn them on (roadmap 93): what Codex sends for a subagent's own thread isn't the
# thread's (not its reply, its steps, its tokens or its turn's end); each subagent is listed under the thread while it
# runs, its end said in the thread with its last words; one that outlives the turn stays listed, and a click on it
# stops it alone (turn/interrupt for its thread), which is said too.
fresh <<J
{"current":"c1","tabs":["c1"],"threads":[{"uid":"c1","title":"C","folder":"C:\\\\proj","mode":1,"provider":1,"session":"","model":"","has_messages":false,"created":$(now),"updated":$(now)}]}
J
rm -f "$W"/proj/acc_u*.json "$W/proj/fake_codex_substop.txt"
probe() { (cd "$W/proj" && wine 'C:\c3\acc_probe.exe' "$@" </dev/null >/dev/null 2>&1); sleep 0.3; }
launch FAKE_STEPS=1
sleep 3
composer "ask a subagent"
for i in 1 2 3 4 5 6 7 8; do   # while it runs (Codex's start can take a moment): until it's listed
    probe 'C:\proj\acc_u1.json'; grep -q check_style "$W/proj/acc_u1.json" 2>/dev/null && break; sleep 0.5
done
sleep 8
composer "start a slow subagent"; sleep 4
probe 'C:\proj\acc_u2.json'
shot t150_codex_subagents
probe 'C:\proj\acc_u3.json' do C3Sidebar "Background task: soak_test, Codex subagent"
sleep 3
probe 'C:\proj\acc_u4.json'
finish
A='exec("def A(n): return json.loads(read(W + \"/proj/acc_u\" + str(n) + \".json\"))", globals())'
check "while one runs: under the thread, by its task name, as Codex's subagent" "$A"' or "Background task: check_style, Codex subagent" in json.dumps(A(1)["sidebar"])'
check "its end said in the thread once, with its last words" 'sum(1 for e in log("c1") if e.get("c3") == "info" and e.get("text","") == "A subagent finished: check_style. Style is clean: no lint errors in src.") == 1'
check "its own reply and its steps aren't the thread's; the thread's reply is" 'not any("Style is clean" in json.dumps(e) and e.get("c3") != "info" for e in log("c1")) and not any("npx eslint" in json.dumps(e) for e in log("c1")) and any("The subagent checked the style." in json.dumps(e) for e in log("c1"))'
check "its tokens aren't the thread's" 'next(t for t in j["threads"] if t["uid"] == "c1").get("ctx_window", 0) != 100000 and next(t for t in j["threads"] if t["uid"] == "c1").get("ctx_used", 0) != 99999'
check "one that outlives the turn: still listed, its default action Stop" "$A"' or any(i["name"] == "Background task: soak_test, Codex subagent" and i["action"] == "Stop" for i in A(2)["sidebar"]["items"])'
check "the click stops it alone: turn/interrupt for its thread and turn" '"\"threadId\":\"th_sub2\",\"turnId\":\"tsub_2\"" in read(W + "/proj/fake_codex_substop.txt")'
check "its stop said in the thread, and it's gone from under the thread" "$A"' or (any(e.get("c3") == "info" and e.get("text","") == "A subagent was stopped: soak_test." for e in log("c1")) and "soak_test" not in json.dumps(A(4)["sidebar"]))'
