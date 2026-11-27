# One background task stopped (roadmap 56a): under the thread, a click on it (a screen reader's default action, "Stop")
# sends stop_task; it says "stopping" until Claude Code says it ended; then its end is said in the thread ("was
# stopped") and it's gone from under the thread, well before it would have finished. c3code declares
# perTaskStopAffordance, so Stop spares the tasks.
fresh <<J
{"current":"a1","tabs":["a1"],"threads":[
 {"uid":"a1","title":"Alpha task","folder":"C:\\\\proj","mode":0,"provider":0,"session":"","model":"","created":$(now),"updated":$(now)}]}
J
rm -f "$W"/proj/acc_s*.json "$W/proj/input_s.txt"
probe() { (cd "$W/proj" && wine 'C:\c3\acc_probe.exe' "$@" </dev/null >/dev/null 2>&1); sleep 0.3; }
launch FAKE_BG=60000 FAKE_STEPS=1 FAKE_INPUT_LOG='C:\proj\input_s.txt'
sleep 3
composer "run the tests in the background"; sleep 5
probe 'C:\proj\acc_s1.json'
probe 'C:\proj\acc_s2.json' do C3Sidebar "Background task: Run the full test suite"
sleep 3
probe 'C:\proj\acc_s3.json'
shot t112_stop_task
finish
A='exec("def A(n): return json.loads(read(W + \"/proj/acc_s\" + str(n) + \".json\"))", globals())'
check "while it runs: under the thread, its default action Stop" "$A"' or any(i["name"].startswith("Background task: Run the full test suite") and i["action"] == "Stop" for i in A(1)["sidebar"]["items"])'
check "c3code declared it stops tasks one at a time; the click sent stop_task for it" '"\"perTaskStopAffordance\":true" in read(W + "/proj/input_s.txt") and "{\"subtype\":\"stop_task\",\"task_id\":\"bg1\"}" in read(W + "/proj/input_s.txt")'
check "its end said in the thread: it was stopped (long before it would have finished)" 'any(e.get("c3") == "info" and e.get("text","").startswith("A background task was stopped: Run the full test suite") for e in log("a1"))'
check "and gone from under the thread" "$A"' or "Background task" not in json.dumps(A(3)["sidebar"]) and "Background task" in json.dumps(A(1)["sidebar"])'
