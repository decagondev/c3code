# Requests in plain words: "new codex thread for the login bug" previews first, then makes a Codex thread with the task
# in the message box; "show me what failed" opens everything that needs you.
fresh <<J
{"current":"t1","tabs":["t1"],"threads":[{"uid":"t1","title":"T","folder":"C:\\\\proj","mode":0,"provider":0,"session":"","model":"","has_messages":false,"created":$(now),"updated":$(now)}]}
J
launch
sleep 1
palette "new codex thread for the login bug"; sleep 2
key Return; sleep 8          # the task is in the message box: send it
palette "show me what failed"; sleep 2
win=$(xdotool search --name "Everything that needs you" 2>/dev/null | head -1)
finish
check "a new Codex thread, the task sent as typed" 'any(t["provider"]==1 and any(e.get("c3")=="user" and e.get("text")=="the login bug" for e in log(t["uid"])) for t in j["threads"])'
check "\"show me what failed\" opened everything that needs you" "'$win' != ''"
