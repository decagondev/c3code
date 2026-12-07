# Codex's commands that outlive the turn (roadmap 98): one still running when its turn ends is listed under the thread
# as a background command (its step is done, the turn ends); its output after the turn isn't a step; its end is said in
# the thread with its exit code and how its output ends; a click on one that runs on stops it
# (thread/backgroundTerminals/terminate with its processId), and that's said too.
fresh <<J
{"current":"c1","tabs":["c1"],"threads":[{"uid":"c1","title":"C","folder":"C:\\\\proj","mode":1,"provider":1,"session":"","model":"","has_messages":false,"created":$(now),"updated":$(now)}]}
J
rm -f "$W"/proj/acc_u*.json "$W/proj/fake_codex_bgstop.txt"
probe() { (cd "$W/proj" && wine 'C:\c3\acc_probe.exe' "$@" </dev/null >/dev/null 2>&1); sleep 0.3; }
launch FAKE_STEPS=1
sleep 3
composer "start a quick server"
for i in $(seq 1 30); do   # until it's listed (Codex's start can take a moment, more on a busy machine)
    probe 'C:\proj\acc_u1.json'; grep -q "npm run serve" "$W/proj/acc_u1.json" 2>/dev/null && break; sleep 0.5
done
sleep 5
composer "start the dev server"; sleep 4
probe 'C:\proj\acc_u2.json'
shot t155_codex_commands
probe 'C:\proj\acc_u3.json' do C3Sidebar "Background task: npm run dev, Codex command"
sleep 3
probe 'C:\proj\acc_u4.json'
finish
A='exec("def A(n): return json.loads(read(W + \"/proj/acc_u\" + str(n) + \".json\"))", globals())'
check "still running when its turn ended: under the thread, as Codex's command" "$A"' or "Background task: npm run serve -- --once, Codex command" in json.dumps(A(1)["sidebar"])'
check "the turn ended as its own, with its reply" 'any("The server is running." in json.dumps(e) for e in log("c1"))'
check "its end said once, with its exit code and how its output ends" 'sum(1 for e in log("c1") if e.get("c3") == "info" and e.get("text","") == "A background command finished: npm run serve -- --once. Exit code 0. Its output ends: listening on 5173 served 1 request.") == 1'
check "its output after the turn isn't a step" 'not any("listening on 5173" in json.dumps(e) for e in log("c1") if e.get("c3") != "info")'
check "one that runs on: still listed, its default action Stop" "$A"' or any(i["name"] == "Background task: npm run dev, Codex command" and i["action"] == "Stop" for i in A(2)["sidebar"]["items"])'
check "the click stops it: thread/backgroundTerminals/terminate with its processId" '"\"processId\":\"4242\"" in read(W + "/proj/fake_codex_bgstop.txt")'
check "its stop said in the thread, and it's gone from under the thread" "$A"' or (any(e.get("c3") == "info" and e.get("text","") == "A background command was stopped: npm run dev." for e in log("c1")) and "npm run dev" not in json.dumps(A(4)["sidebar"]))'
