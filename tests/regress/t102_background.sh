# Work that outlives the turn (roadmap 44a): Claude's background task, listed under the thread while it runs (Claude
# Code's own housekeeping left out), its end said in the thread after the turn (with the summary and the output file),
# and gone from the list; one that failed is in everything that needs you.
fresh <<J
{"current":"a1","tabs":["a1"],"threads":[
 {"uid":"a1","title":"Alpha task","folder":"C:\\\\proj","mode":0,"provider":0,"session":"","model":"","created":$(now),"updated":$(now)}]}
J
rm -f "$W"/proj/acc_b*.json
probe() { (cd "$W/proj" && wine 'C:\c3\acc_probe.exe' "$@" </dev/null >/dev/null 2>&1); sleep 0.3; }
launch FAKE_BG=9000 FAKE_STEPS=1
sleep 3
composer "run the tests in the background"; sleep 4
probe 'C:\proj\acc_b1.json'
shot t102_background
sleep 8
probe 'C:\proj\acc_b2.json'
finish
launch FAKE_BG=3000 FAKE_BG_FAIL=1 FAKE_STEPS=1
sleep 3
composer "and again"; sleep 7
key ctrl+shift+a; sleep 1.5
probe 'C:\proj\acc_b3.json'
key Escape; sleep 0.5
finish
A='exec("def A(n): return json.loads(read(W + \"/proj/acc_b\" + str(n) + \".json\"))", globals())'
check "while it runs: under the thread, as background work (not Claude Code's own housekeeping)" "$A"' or ("Background task: Run the full test suite, local_bash" in json.dumps(A(1)["sidebar"]) and "housekeeping" not in json.dumps(A(1)["sidebar"]))'
check "its end, after the turn: said in the thread, with the summary and the output file" 'any(e.get("c3") == "info" and e.get("text","") == "A background task finished: Run the full test suite. 212 tests passed. Its output: /tmp/claude/tasks/bg1.output" for e in log("a1"))'
check "and gone from under the thread" "$A"' or "Background task" not in json.dumps(A(2)["sidebar"])'
check "one that failed: said as an error, and in everything that needs you" "$A"' or (any(e.get("c3") == "error" and e.get("text","").startswith("A background task failed: Run the full test suite. Exited with code 1") for e in log("a1")) and "a background task failed" in json.dumps(A(3)["C3Inbox/list"]))'
