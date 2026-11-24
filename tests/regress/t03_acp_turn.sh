# An ACP agent (Grok): initialize, session, prompt, streamed reply, end of turn.
fresh <<J
{"current":"g1","tabs":["g1"],"threads":[{"uid":"g1","title":"G","folder":"C:\\\\proj","mode":0,"provider":2,"session":"","model":"","has_messages":false,"created":$(now),"updated":$(now)}]}
J
launch
composer "hello grok"
sleep 5; key alt+a; sleep 3; key alt+a; sleep 6   # the fake asks to run npm test (and maybe more)
finish
check "the message is logged" 'any(e.get("c3")=="user" and e.get("text")=="hello grok" for e in log("g1"))'
check "the turn finished" 'any(e.get("c3")=="done" for e in log("g1"))'
check "a session id was saved" 'thread(lambda t: t["uid"]=="g1")["session"] != ""'
