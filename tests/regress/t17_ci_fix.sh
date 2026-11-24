# CI checks through gh: a failing check is reported, and the chip hands the failed log to the agent.
source ./repo.sh
if ! make_repo; then echo "  skip  (no Git for Windows)"; return 0; fi
rm -f "$W/rtest/fake_claude_msgs.txt"
fresh <<J
{"current":"r1","tabs":["r1"],"threads":[{"uid":"r1","title":"R","folder":"C:\\\\rtest","mode":0,"provider":0,"session":"","model":"","has_messages":true,"created":$(now),"updated":$(now)}]}
J
launch FAKE_GH_CI=fail
sleep 3; palette "check ci"; sleep 8
click 460 670; sleep 8
finish
check "CI reported the failing check" 'any("CI: 1 failing (build)" in e.get("text","") for e in log("r1"))'
check "the agent got the failed log" '"expected 3000, got NaN" in read(W + "/rtest/fake_claude_msgs.txt")'
