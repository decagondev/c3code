# Esc interrupts the turn, in each agent's own protocol: a control request for Claude, turn/interrupt for Codex.
fresh <<J
{"current":"t1","tabs":["t1","c1"],"threads":[
 {"uid":"t1","title":"T","folder":"C:\\\\proj","mode":0,"provider":0,"session":"","model":"","has_messages":false,"created":$(now),"updated":$(now)},
 {"uid":"c1","title":"C","folder":"C:\\\\proj","mode":3,"provider":1,"session":"","model":"","has_messages":false,"created":$(now),"updated":$(now)}]}
J
rm -f "$W/proj/fake_claude_msgs.txt" "$W/proj/fake_codex_log.txt"
launch FAKE_STREAM_MS=600
composer "a long task"
sleep 3; key Escape; sleep 5
key ctrl+2; sleep 1
composer "another long task"
sleep 4; key alt+a; sleep 1; key Escape; sleep 6
finish
check "the Claude turn was interrupted" 'any(e.get("c3")=="done" and e.get("text","").startswith("Interrupted") for e in log("t1"))'
check "Codex got turn/interrupt" '"turn/interrupt" in read(W + "/proj/fake_codex_log.txt")'
check "both turns ended" 'not any(t.get("busy") for t in j["threads"])'
