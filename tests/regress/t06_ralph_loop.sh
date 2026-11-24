# The Ralph loop: PROMPT.md and fix_plan.md appear, fresh sessions, done when the agent says so (3rd turn).
fresh <<J
{"current":"t1","tabs":["t1"],"threads":[{"uid":"t1","title":"T","folder":"C:\\\\proj","mode":0,"provider":0,"session":"","model":"","has_messages":true,"created":$(now),"updated":$(now)}]}
J
rm -f "$W/proj/PROMPT.md" "$W/proj/fix_plan.md" "$W/proj/fake_turns.txt"
launch FAKE_DONE_AFTER=3
palette "ralph"; sleep 3.5
click 638 183; typ "regress loop"
click 633 300; typ "Make the port configurable."
click 900 573
sleep 45
finish
check "PROMPT.md and fix_plan.md were created" 'os.path.exists(W + "/proj/PROMPT.md") and os.path.exists(W + "/proj/fix_plan.md")'
check "the loop finished after 3 iterations" 'any("Loop finished after 3 iterations" in e.get("text","") for t in j["threads"] for e in log(t["uid"]))'
