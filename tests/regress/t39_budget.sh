# A spending limit per thread: the turn that reaches it says so; after it, nothing more is sent.
rm -f "$W/proj/fake_claude_msgs.txt"
fresh <<J
{"current":"b1","tabs":["b1"],"threads":[{"uid":"b1","title":"B","folder":"C:\\\\proj","mode":0,"provider":0,"session":"","model":"","has_messages":true,"budget":0.01,"created":$(now),"updated":$(now)}]}
J
launch
sleep 3; composer "the first message"; sleep 10
composer "the second message"; sleep 5
finish
check "it reached its limit, and said so" 'any("reached its spending limit" in e.get("text","") for e in log("b1"))'
check "the second message wasn't sent" 'any(e.get("text","").startswith("Not sent: this thread has reached its spending limit") for e in log("b1")) and "the second message" not in read(W + "/proj/fake_claude_msgs.txt")'
