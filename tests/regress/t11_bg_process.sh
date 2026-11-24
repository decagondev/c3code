# A background process (&command): its output is captured and can be sent to the agent.
fresh <<J
{"current":"t1","tabs":["t1"],"threads":[{"uid":"t1","title":"T","folder":"C:\\\\proj","mode":0,"provider":0,"session":"","model":"","has_messages":true,"created":$(now),"updated":$(now)}]}
J
rm -f "$W/proj/fake_claude_msgs.txt"
launch
composer "&echo background-hello & echo second-line"
sleep 5
click 470 136; sleep 1.5            # the panel's "Send output to the agent"
composer "what did it print"
sleep 8
finish
check "the agent got the process output" '"background-hello" in read(W + "/proj/fake_claude_msgs.txt") and "second-line" in read(W + "/proj/fake_claude_msgs.txt")'
