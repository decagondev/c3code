# Where Claude Code compacts, chosen for a thread (roadmap 86a): "Where Claude Code compacts..." offers Claude Code's
# own setting, a window, the model's tuned one, or auto-compact off. Off goes to the running session at once
# (apply_flag_settings) and the meter says it won't compact; a window is given as the session starts again (one
# --settings), so it resumes with it on the next message, and the meter names where it compacts. Kept with the thread.
fresh <<J
{"current":"a1","tabs":["a1"],"threads":[
 {"uid":"a1","title":"Alpha task","folder":"C:\\\\proj","mode":0,"provider":0,"session":"","model":"","created":$(now),"updated":$(now)}]}
J
rm -f "$W/proj/fake_context" "$W/proj/fake_claude_flags.txt" "$W/proj/fake_claude_args.txt" "$W"/proj/menu*.txt
launch FAKE_STEPS=1 C3_TEST_MENU_DUMP='C:\proj\menu.txt'
sleep 3
composer "hello"; sleep 8
palette "where claude code compacts"
for i in $(seq 1 30); do [ -s "$W/proj/menu.txt" ] && break; sleep 0.2; done; sleep 0.5
cp "$W/proj/menu.txt" "$W/proj/menu1.txt"
for i in 1 2 3 4 5 6 7; do key Down; done; key Return; sleep 4   # auto-compact off
cp "$APP/index.json" "$W/proj/index1.json"
shot t144_compact_off
rm -f "$W/proj/menu.txt"
palette "where claude code compacts"
for i in $(seq 1 30); do [ -s "$W/proj/menu.txt" ] && break; sleep 0.2; done; sleep 0.5
cp "$W/proj/menu.txt" "$W/proj/menu2.txt"
for i in 1 2 3; do key Down; done; key Return; sleep 3       # a 300K window
composer "more"; sleep 9
shot t144_compact_window
finish
T='exec("def T(f): return next(t for t in json.load(open(W + \"/proj/\" + f))[\"threads\"] if t[\"uid\"] == \"a1\")\ndef I(k): return [e.get(\"text\",\"\") for e in log(\"a1\") if e.get(\"c3\") == k]", globals())'
check "offered: its own setting, the windows, the model's tuned one, off; the one chosen checked" "$T"' or (read(W + "/proj/menu1.txt").splitlines() == ["*Claude Code\x27s own setting", "A 200K window", "A 300K window", "A 400K window", "A 600K window", "The window tuned for the model", "Auto-compact off"] and read(W + "/proj/menu2.txt").splitlines()[6] == "*Auto-compact off")'
check "off: to the running session at once, and said" "$T"' or ("\"autoCompactEnabled\":false" in read(W + "/proj/fake_claude_flags.txt") and any("Auto-compact is off for this thread now" in x for x in I("info")))'
check "off: the meter's numbers say it won't compact; kept with the thread" "$T"' or (T("index1.json")["ctx_compact"] == -1 and T("index1.json").get("compact") == "off")'
check "a window: the session resumes with it, in one --settings" "$T"' or (any("Where Claude Code compacts: a 300K window. Its session resumes with it on your next message." in x for x in I("info")) and "autoCompactWindow" in read(W + "/proj/fake_claude_args.txt").splitlines()[-1] and "300000" in read(W + "/proj/fake_claude_args.txt").splitlines()[-1] and read(W + "/proj/fake_claude_args.txt").splitlines()[-1].count("--settings") == 1 and "--resume" in read(W + "/proj/fake_claude_args.txt").splitlines()[-1])'
check "a window: where it compacts, by its own measure, kept" 'next(t for t in j["threads"] if t["uid"] == "a1")["ctx_window"] == 300000 and next(t for t in j["threads"] if t["uid"] == "a1")["ctx_compact"] == 267000 and next(t for t in j["threads"] if t["uid"] == "a1")["compact"] == "300000"'
