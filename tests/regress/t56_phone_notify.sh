# Phone notifications through ntfy (a stand-in server): a finished turn, and a thread that needs you, each send a push.
LOGF=/tmp/c3_t56_push.txt; rm -f "$LOGF"
pkill -f "fake_push.py 38874" 2>/dev/null; sleep 0.3   # a server left by an interrupted run
python3 "$ROOT/tests/fake_push.py" 38874 "$LOGF" > /dev/null 2>&1 & PUSHPID=$!
sleep 1
fresh <<J
{"current":"t1","tabs":["t1","c1"],"settings":{"push_service":1,"push_ntfy":"http://127.0.0.1:38874/c3topic","push_away_only":false,"push_tg_token":"plain-should-not-stay"},
 "threads":[{"uid":"t1","title":"T","folder":"C:\\\\proj","mode":0,"provider":0,"session":"","model":"","has_messages":false,"created":$(now),"updated":$(now)},
 {"uid":"c1","title":"C","folder":"C:\\\\proj","mode":3,"provider":1,"session":"","model":"","has_messages":false,"created":$(now),"updated":$(now)}]}
J
launch
composer "hello"; sleep 9
key ctrl+2; sleep 1
composer "do the task"; sleep 6
key alt+a; sleep 3; key alt+a; sleep 5
finish
kill $PUSHPID 2>/dev/null
check "a finished turn: a push to the topic" 'any(json.loads(l)["path"] == "/c3topic" and json.loads(l)["title"] == "c3code: hello" and "finished its turn" in json.loads(l)["body"] for l in read("/tmp/c3_t56_push.txt").splitlines())'
check "a thread that needs you: a push" 'any(json.loads(l)["title"] == "c3code: do the task" and "Codex needs approval" in json.loads(l)["body"] and json.loads(l)["tags"] == "raising_hand" for l in read("/tmp/c3_t56_push.txt").splitlines())'
check "the settings were kept; a token that isn't sealed wasn't" 'j["settings"]["push_service"] == 1 and j["settings"]["push_ntfy"].endswith("/c3topic") and "push_tg_token" not in j["settings"]'
