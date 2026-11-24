# The review gate: with it on, a commit waits for a second agent's review; APPROVE lets it through.
source ./repo.sh
if ! make_repo changed; then echo "  skip  (no Git for Windows)"; return 0; fi
printf 'APPROVE\n' > "$W/rtest/approve.txt"; printf 'approve.txt\n' >> "$W/rtest/.gitignore"
fresh <<J
{"current":"r1","tabs":["r1"],"threads":[{"uid":"r1","title":"R","folder":"C:\\\\rtest","mode":0,"provider":0,"session":"","model":"","has_messages":true,"created":$(now),"updated":$(now)}]}
J
launch FAKE_REPLY_FILE=approve.txt
sleep 3; palette "turn on the review gate"; sleep 1.5
palette "commit"; sleep 3
key ctrl+Return; sleep 25
finish
check "the gate is on for the project" 'any(v.get("review_gate") == "yes" for v in j["settings"].get("projects", j["settings"].get("project_settings", {})).values())'
check "the review came first, then the commit" 'any("Review gate: approved; committing" in e.get("text","") for e in log("r1"))'
check "the commit went through" 'any(e.get("c3")=="info" and e.get("text","").startswith("Committed") for e in log("r1"))'

# CHANGES: the findings in the thread, the dialog asks; No sends them to the agent and nothing is committed (work/review_gate)
make_repo changed
printf 'CHANGES\n- app.js:1: PORT is not checked for a number\n' > "$W/rtest/changes.txt"; printf 'changes.txt\napprove.txt\n' >> "$W/rtest/.gitignore"
fresh <<J
{"current":"r1","tabs":["r1"],"threads":[{"uid":"r1","title":"R","folder":"C:\\\\rtest","mode":0,"provider":0,"session":"","model":"","has_messages":true,"created":$(now),"updated":$(now)}]}
J
launch FAKE_REPLY_FILE=changes.txt
sleep 3
palette "turn on the review gate"; sleep 1.5
palette "commit"; sleep 3
key ctrl+Return; sleep 20
key alt+n; sleep 8
finish
check "the findings are in the thread" 'any("Review gate: changes requested (1 problem)" in e.get("text","") and "app.js:1: PORT is not checked"  in e.get("text","") for e in log("r1"))'
check "No: they went to the agent" 'any(e.get("c3")=="user" and "A review of your changes found these problems" in e.get("text","") for e in log("r1"))'
check "nothing was committed" 'not any(e.get("c3")=="info" and e.get("text","").startswith("Committed") for e in log("r1"))'
