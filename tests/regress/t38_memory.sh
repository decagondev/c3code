# Project memory: a new thread's first message brings up a related earlier thread; its chip gives the agent what it found.
rm -f "$W/proj/fake_claude_msgs.txt"
fresh <<J
{"current":"n1","tabs":["n1"],"threads":[
 {"uid":"o1","title":"Websocket fix","folder":"C:\\\\proj","mode":0,"provider":0,"session":"","model":"","has_messages":true,"archived":true,"created":$(now),"updated":$(now)},
 {"uid":"n1","title":"New","folder":"C:\\\\proj","mode":0,"provider":0,"session":"","model":"","has_messages":false,"created":$(now),"updated":$(now)}]}
J
cat > "$APP/threads/o1.jsonl" <<'L'
{"c3":"user","text":"fix the websocket reconnect bug"}
{"type":"assistant","message":{"content":[{"type":"text","text":"The reconnect logic lives in src/ws.js; I added exponential backoff and a jitter so reconnecting clients don't stampede."}]}}
L
launch
sleep 3; composer "the websocket reconnect is flaky again"; sleep 10
click 460 670; sleep 10      # "Related earlier thread: ... (give the agent what it found)"
finish
check "the related thread's conclusion went to the agent" '"exponential backoff" in read(W + "/proj/fake_claude_msgs.txt") and "Websocket fix" in read(W + "/proj/fake_claude_msgs.txt")'
