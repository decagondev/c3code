# A judge for races: after a race, a reviewer agent compares the attempts; its pick is recorded in the racers' threads.
source ./repo.sh
if ! make_repo; then echo "  skip  (no Git for Windows)"; return 0; fi
printf 'WINNER: 2\nIt validates the port and adds a test; attempt 1 only reads the variable.' > "$W/judge_reply.txt"
fresh <<J
{"current":"r1","tabs":["r1"],"threads":[{"uid":"r1","title":"R","folder":"C:\\\\rtest","mode":0,"provider":0,"session":"","model":"","has_messages":true,"created":$(now),"updated":$(now)}]}
J
launch FAKE_REPLY_FILE='C:\judge_reply.txt'
sleep 3; palette "race agents"; sleep 2
typ "make the port configurable"; key Return; sleep 1.5
key Up; key Up; key Return
sleep 30
click 30 420; sleep 1          # back to the main window (the Race window is in front)
palette "ask a judge"; sleep 15
finish
check "the judge's pick is in the racers' threads" 'sum(any(e.get("text","").startswith("Race judge picks #2") for e in log(t["uid"])) for t in j["threads"] if t["title"].startswith("Race 1")) == 2'
check "with its reasons" 'any("validates the port" in e.get("text","") for t in j["threads"] if t["title"].startswith("Race 1") for e in log(t["uid"]))'
