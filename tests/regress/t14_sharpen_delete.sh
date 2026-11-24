# The prompt sharpener: a hidden read-only helper thread rewrites the request, then is deleted (EV_CLOSING path).
fresh <<J
{"current":"t1","tabs":["t1"],"threads":[{"uid":"t1","title":"T","folder":"C:\\\\proj","mode":0,"provider":0,"session":"","model":"","has_messages":true,"created":$(now),"updated":$(now)}]}
J
rm -f "$W/proj/fake_claude_args.txt"
launch
click 700 760; typ "make the login thing better"
key ctrl+shift+s
sleep 12
finish
check "the helper ran read-only" '"--permission-mode plan" in read(W + "/proj/fake_claude_args.txt")'
check "the helper is gone; only the real thread remains" '[t["uid"] for t in j["threads"]] == ["t1"]'
