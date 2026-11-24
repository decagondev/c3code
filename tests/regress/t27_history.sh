# Your sent messages come back with Up in an empty message box (the history follows EV_SENT from the core).
fresh <<J
{"current":"t1","tabs":["t1"],"threads":[{"uid":"t1","title":"T","folder":"C:\\\\proj","mode":0,"provider":0,"session":"","model":"","has_messages":true,"created":$(now),"updated":$(now)}]}
J
launch
composer "remember this message"
sleep 8
click 700 760; key Up; sleep 1
finish
check "Up brought the sent message back" 'thread(lambda t: t["uid"]=="t1").get("draft","") == "remember this message"'
