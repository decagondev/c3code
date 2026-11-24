# Comments on diff lines: double-click a line in the review panel, write a note, send all notes to the agent at once.
source ./repo.sh
if ! make_repo changed; then echo "  skip  (no Git for Windows)"; return 0; fi
rm -f "$W/rtest/fake_claude_msgs.txt"
fresh <<J
{"current":"r1","tabs":["r1"],"threads":[{"uid":"r1","title":"R","folder":"C:\\\\rtest","mode":0,"provider":0,"session":"","model":"","has_messages":true,"created":$(now),"updated":$(now)}]}
J
launch
sleep 3; palette "review changes"; sleep 4
key Down; sleep 2
xdotool mousemove 520 196 click --repeat 2 --delay 90 1 2>/dev/null; sleep 1.5
typ "validate the PORT value"; key Return; sleep 1
click 1006 96; sleep 8
finish
check "the agent got the comment with its file and line" 'any(e.get("c3")=="user" and all(s in e.get("text","") for s in ("validate the PORT value", "app.js", "`+const port = process.env.PORT || 3000;`")) for e in log("r1"))'
check "the comment is kept with the thread, as sent" 'thread(lambda t: t["uid"]=="r1").get("review", [{}])[0].get("state") == "sent"'
