# Does plain language help? (features/plain_trial_ui.c, work/plain_trial, roadmap 27a): one task, twice on Claude, each in
# its own worktree, the mode off and standard; when both have settled, the report in the thread it was started from.
source ./repo.sh
if ! make_repo; then echo "  skip  (no Git for Windows)"; return 0; fi
rm -f "$W/rtest/in.log"
fresh <<J
{"current":"t1","tabs":["t1"],"threads":[{"uid":"t1","title":"Trial base","folder":"C:\\\\rtest","mode":0,"provider":0,"session":"","model":"","has_messages":true,"created":$(now),"updated":$(now)}]}
J
launch 'FAKE_INPUT_LOG=C:\rtest\in.log'
sleep 3; palette "does it help"; sleep 2
typ "make the port configurable"; key Return; sleep 1.5
key s; sleep 35
shot t89_plain_trial
key ctrl+Tab; sleep 1.5; shot t89_report
finish
IN='exec("L=[json.loads(l) for l in read(W + \"/rtest/in.log\").splitlines() if \"\\\"type\\\":\\\"user\\\"\" in l]; T=[json.dumps(x) for x in L]", globals())'
check "two trial threads on Claude, each in its own worktree, the mode off and standard" 'sorted((t["provider"], t.get("plain")) for t in j["threads"] if t["title"].startswith("Plain trial 1")) == [(0, "off"), (0, "standard")] and all(".worktrees" in t["folder"] for t in j["threads"] if t["title"].startswith("Plain trial 1"))'
check "the task went to both; the rules only to the side with the mode" "$IN"' or (sum(1 for x in T if "make the port configurable" in x) == 2 and sum(1 for x in T if "make the port configurable" in x and "Plain-language mode (standard)" in x) == 1)'
check "the report, in the thread it was started from, said for what it is" 'any(e.get("c3") == "plain_trial" and "| without the mode | with it (standard) |" in e.get("text","") and "| the checker" in e.get("text","") and "one run of each" in e.get("text","") for e in log("t1"))'
