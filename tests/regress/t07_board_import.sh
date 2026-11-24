# The board imports GitHub issues through gh (the fake one) into the backlog.
fresh <<J
{"current":"t1","tabs":["t1"],"threads":[{"uid":"t1","title":"T","folder":"C:\\\\proj","mode":0,"provider":0,"session":"","model":"","has_messages":true,"created":$(now),"updated":$(now)}]}
J
launch
key ctrl+shift+b; sleep 2
click 480 87; sleep 2
finish
check "two issues landed in the backlog" 'sorted(c.get("issue") for c in j["settings"].get("backlog", [])) == [12, 15]'
