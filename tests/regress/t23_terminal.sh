# The terminal: a persistent shell in the thread's folder (cd persists), and its output handed to the agent.
# (After the terminal opens, only the mouse: this display has no window manager to move the keyboard focus back.)
rm -rf "$W/proj/tsub"
fresh <<J
{"current":"t1","tabs":["t1"],"settings":{"terminal_pty":false},"threads":[{"uid":"t1","title":"T","folder":"C:\\\\proj","mode":0,"provider":0,"session":"","model":"","has_messages":true,"created":$(now),"updated":$(now)}]}
J
launch
rm -f "$W/proj/fake_claude_msgs.txt"
click 700 760; typ "what does the terminal say"   # the message waits in the box
key ctrl+shift+grave; sleep 3
typ "mkdir tsub"; key Return; sleep 1.5
typ "cd tsub"; key Return; sleep 1.5
typ "cd"; key Return; sleep 1.5
typ "echo term-ok"; key Return; sleep 2
click 233 173; sleep 1.5          # "Send output to the agent": attached to the waiting message
click 1209 760; sleep 8           # Send
finish
check "the shell ran in the thread's folder" 'os.path.isdir(W + "/proj/tsub")'
check "the output went with the message" 'any(e.get("c3")=="user" and e.get("context_cmd")=="terminal" for e in log("t1"))'
check "the agent got it" '"From my terminal in this project" in read(W + "/proj/fake_claude_msgs.txt")'
