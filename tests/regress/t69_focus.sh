# Everything that needs you: approvals first, then the rest (a reply you haven't read), in one list. And quiet hours:
# a finished turn's push is held for the digest; a thread that needs you still comes through.
LOGF=/tmp/c3_t69_push.txt; rm -f "$LOGF"
pkill -f "fake_push.py 38879" 2>/dev/null; sleep 0.3
python3 "$ROOT/tests/fake_push.py" 38879 "$LOGF" > /dev/null 2>&1 & PUSHPID=$!
sleep 1
fresh <<J
{"current":"c1","tabs":["c1","u1"],"settings":{"push_service":1,"push_ntfy":"http://127.0.0.1:38879/c3topic","push_away_only":false,"push_quiet":"00:00-23:59","push_quiet_urgent":true},
 "threads":[{"uid":"c1","title":"Needs approval","folder":"C:\\\\proj","mode":3,"provider":1,"session":"","model":"","has_messages":false,"created":$(now),"updated":$(now)},
 {"uid":"u1","title":"Unread reply","folder":"C:\\\\proj","mode":0,"provider":0,"session":"","model":"","has_messages":false,"created":$(now),"updated":$(now)}]}
J
launch FAKE_STREAM_MS=300
composer "do the task"; sleep 6            # Codex: it asks
key ctrl+2; sleep 1; composer "hello"; sleep 0.5; key ctrl+1; sleep 10   # Claude: its reply arrives while you're elsewhere (unread; in quiet hours)
key ctrl+shift+a; sleep 2
win=$(xdotool search --name "Everything that needs you .* 2" 2>/dev/null | head -1)
finish
kill $PUSHPID 2>/dev/null
check "one list: the approval and the unread reply (2)" "'$win' != ''"
check "quiet hours: the finished turn's push held for the digest" 'not any("finished its turn" in l for l in read("/tmp/c3_t69_push.txt").splitlines()) if os.path.exists("/tmp/c3_t69_push.txt") else True'
check "but a thread that needs you still comes through" 'os.path.exists("/tmp/c3_t69_push.txt") and any("raising_hand" in l for l in read("/tmp/c3_t69_push.txt").splitlines())'
