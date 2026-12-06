# A thread on a c3code server: the desktop creates it on a real c3code-server (native, this machine), sends a message,
# and shows the server's conversation.
SRV="$ROOT/build/c3code-server"
[ -x "$SRV" ] || { echo "  skip  (no c3code-server build)"; return 0; }
gcc -O2 -w -o "$ROOT/build/fake_claude_native" "$ROOT/tests/fake_claude.c" -lpthread 2>/dev/null
RD=$(mktemp -d); mkdir -p "$RD/proj" "$RD/data"
(cd "$RD" && FAKE_STREAM_MS=50 FAKE_STEPS=2 "$SRV" --port 8799 --token remtok --data "$RD/data" --claude "$ROOT/build/fake_claude_native" > "$RD/srv.txt" 2>&1 &)
sleep 1
fresh <<J
{"current":"t1","tabs":["t1"],"threads":[{"uid":"t1","title":"T","folder":"C:\\\\proj","mode":0,"provider":0,"session":"","model":"","has_messages":true,"created":$(now),"updated":$(now)}]}
J
launch
sleep 3; palette "run a new thread on a c3code server"; sleep 1.5
typ "http://127.0.0.1:8799/?t=remtok"; key Return; sleep 1
typ "$RD/proj"; key Return; sleep 1
key Return; sleep 4          # the agent: claude (as suggested)
composer "hello from the desktop"; sleep 12
shot t37_remote
finish
curl -s -H "Authorization: Bearer remtok" "http://127.0.0.1:8799/api/thread?id=1" > "$RD/thread.json"
pkill -TERM -f -- "c3code-server --port 8799 --token remtok" 2>/dev/null   # (its own server alone: another check's may be running)
check "the server has the thread, with the desktop's message and the agent's reply" '"hello from the desktop" in read("'"$RD"'/thread.json") and "The port is set" in read("'"$RD"'/thread.json")'
check "the desktop keeps it as a remote thread" 'any(t.get("remote", {}).get("id") == 1 and t["remote"].get("port") == 8799 for t in j["threads"])'
check "the server link is remembered for next time" 'j["settings"].get("remote_server_last") == "http://127.0.0.1:8799/?t=remtok"'
