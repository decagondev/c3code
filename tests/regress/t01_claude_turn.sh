# A Claude turn: the message goes out, the reply and result are logged, the session is saved.
fresh <<J
{"current":"t1","tabs":["t1"],"threads":[{"uid":"t1","title":"T","folder":"C:\\\\proj","mode":0,"provider":0,"session":"","model":"","has_messages":false,"created":$(now),"updated":$(now)}]}
J
launch
composer "hello regression"
sleep 9
finish
check "the message is logged" 'any(e.get("c3")=="user" and e.get("text")=="hello regression" for e in log("t1"))'
check "the turn finished (result)" 'any(e.get("type")=="result" for e in log("t1"))'
check "the session id was saved" 'thread(lambda t: t["uid"]=="t1")["session"] != ""'
