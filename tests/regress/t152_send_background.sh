# Sent to the background (roadmap 95): while Claude Code runs a command in the foreground (the turn waits on it),
# Ctrl+K has "Send to background: X"; it sends background_tasks for that command's tool_use_id, as Claude Code's own
# Ctrl+B. The thread says it went and Claude Code goes on with the turn; the command is a background task from then
# (under the thread, with Stop); its end is said after the turn.
fresh <<J
{"current":"a1","tabs":["a1"],"threads":[
 {"uid":"a1","title":"Alpha task","folder":"C:\\\\proj","mode":0,"provider":0,"session":"","model":"","created":$(now),"updated":$(now)}]}
J
rm -f "$W"/proj/acc_g*.json "$W/proj/fake_claude_bg.txt"
probe() { (cd "$W/proj" && wine 'C:\c3\acc_probe.exe' "$@" </dev/null >/dev/null 2>&1); sleep 0.3; }
launch FAKE_STEPS=1
sleep 3
composer "run the slow tests in front"; sleep 2.5
probe 'C:\proj\acc_g1.json'
palette "send to background"; sleep 1.5
probe 'C:\proj\acc_g2.json'
shot t152_send_background
sleep 6
finish
A='exec("def A(n): return json.loads(read(W + \"/proj/acc_g\" + str(n) + \".json\"))", globals())'
check "in the foreground: not under the thread as a background task" "$A"' or "Run the slow tests" not in json.dumps(A(1)["sidebar"])'
check "sent: background_tasks for that command's tool_use_id" '"\"subtype\":\"background_tasks\",\"tool_use_id\":\"tu_fg\"" in read(W + "/proj/fake_claude_bg.txt")'
check "said in the thread; Claude Code went on with the turn, which ended before the command did" 'any(e.get("c3") == "info" and e.get("text","") == "Sent to the background: Run the slow tests. Claude Code goes on." for e in log("a1")) and [i for i, e in enumerate(log("a1")) if "go on in the background" in json.dumps(e)][0] < [i for i, e in enumerate(log("a1")) if e.get("text","").startswith("A background task finished: Run the slow tests")][0]'
check "a background task from then: under the thread, with Stop" "$A"' or any(i["name"].startswith("Background task: Run the slow tests") and i["action"] == "Stop" for i in A(2)["sidebar"]["items"])'
check "its end said after the turn, with its output file" 'any(e.get("c3") == "info" and e.get("text","").startswith("A background task finished: Run the slow tests.") and "bgf.output" in e.get("text","") for e in log("a1"))'
