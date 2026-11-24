# Requests the rules don't know: a quick model picks the command (only when asked), shown for you to run; and modes and
# commits by name.
source ./repo.sh
if ! make_repo changed; then echo "  skip  (no Git for Windows)"; return 0; fi
printf 'Outline of this thread\n' > "$W/rtest/pick.txt"
fresh <<J
{"current":"r1","tabs":["r1"],"threads":[{"uid":"r1","title":"R","folder":"C:\\\\rtest","mode":0,"provider":0,"session":"","model":"","has_messages":true,"created":$(now),"updated":$(now)}]}
J
printf '{"c3":"user","text":"make the port configurable"}\n{"type":"result","subtype":"success"}\n' > "$APP/threads/r1.jsonl"
launch FAKE_REPLY_FILE=pick.txt
sleep 1
palette "plan mode"; sleep 2
palette "commit as Fix the port"; sleep 3
cw=$(xdotool search --name "Commit changes" 2>/dev/null | head -1)
key Escape; sleep 1
palette "give me an overview of everything we did"; sleep 9   # no rule knows it: ask the quick model (the only item)
key Return; sleep 2                                           # its pick, at the top of the palette: run it
win=$(xdotool search --name "Outline .* R" 2>/dev/null | head -1)   # (last: closing windows doesn't hand the keyboard back cleanly under Wine)
finish
check "the quick model's pick, run from the palette: the outline" "'$win' != ''"
check "\"plan mode\": the thread is in Claude's plan mode" 'any(t["uid"]=="r1" and t["mode"]==2 for t in j["threads"])'
check "\"commit as ...\": the commit dialog, to check and commit" "'$cw' != ''"
