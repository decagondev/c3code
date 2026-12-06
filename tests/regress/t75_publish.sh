# A thread shared with the team (features/publish.c, roadmap 15b): it runs on the desktop; a real c3code-server
# (native, this machine) keeps a live copy. A teammate follows it there and comments; the comment comes back into the
# desktop's conversation (and so into the copy).
SRV="$ROOT/build/c3code-server"
[ -x "$SRV" ] || { echo "  skip  (no c3code-server build)"; return 0; }
RD=$(mktemp -d); mkdir -p "$RD/data"
(cd "$RD" && "$SRV" --port 8798 --token pubtok --name Owner --data "$RD/data" > "$RD/srv.txt" 2>&1 &)
sleep 1
SA() { curl -s -H "Authorization: Bearer $1" ${3:+-d "$3"} "http://127.0.0.1:8798$2"; }
TANA=$(SA pubtok /api/people/add '{"name":"Ana"}' | python3 -c "import json,sys; print(json.load(sys.stdin)['token'])")
TCY=$(SA pubtok /api/people/add '{"name":"Cy"}' | python3 -c "import json,sys; print(json.load(sys.stdin)['token'])")
fresh <<J
{"current":"t1","tabs":["t1"],"threads":[{"uid":"t1","title":"Fix login","folder":"C:\\\\proj","mode":0,"provider":0,"session":"","model":"","has_messages":false,"created":$(now),"updated":$(now)}]}
J
launch
sleep 3; composer "hello team"; sleep 8
palette "share this thread with the team"; sleep 1.5
typ "http://127.0.0.1:8798/?t=$TANA"; key Return; sleep 1
key ctrl+a; typ "comment"; key Return; sleep 6
SA "$TCY" "/api/thread?id=1" > "$RD/cy1.json"
SA "$TCY" /api/comment '{"id":1,"text":"nice work, check the tokens"}' > /dev/null
sleep 7
SA "$TCY" "/api/thread?id=1" > "$RD/cy2.json"
shot t75_publish
finish
pkill -TERM -f -- "c3code-server --port 8798 --token pubtok" 2>/dev/null   # (its own server alone: another check's may be running)
check "shared: the team follows the desktop's conversation on the server (Ana's, shared to comment)" '"hello team" in read("'"$RD"'/cy1.json") and "\"owner\":\"Ana\"" in read("'"$RD"'/cy1.json") and "\"share\":\"comment\"" in read("'"$RD"'/cy1.json")'
check "a teammate's comment comes back into the desktop's conversation, and so into the copy" '"Cy commented on the team server: nice work, check the tokens" in read("'"$RD"'/cy2.json")'
check "the desktop keeps it shared (the server, its copy)" 'any(t.get("published", {}).get("id") == 1 and t["published"].get("port") == 8798 for t in j["threads"])'
