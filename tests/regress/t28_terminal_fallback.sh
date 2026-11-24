# The terminal's full-screen mode (a pseudo-console) falls back to the simple mode when the pseudo-console sends nothing,
# as Wine's does: the terminal still works.
rm -rf "$W/proj/fbdir"
fresh <<J
{"current":"t1","tabs":["t1"],"settings":{"terminal_pty":true},"threads":[{"uid":"t1","title":"T","folder":"C:\\\\proj","mode":0,"provider":0,"session":"","model":"","has_messages":true,"created":$(now),"updated":$(now)}]}
J
launch
key ctrl+shift+grave; sleep 7          # the check runs after 4 seconds
typ "mkdir fbdir"; key Return; sleep 3
shot t28_after
finish
check "the setting was kept" 'j["settings"].get("terminal_pty") is True'
check "after the fallback, commands run" 'os.path.isdir(W + "/proj/fbdir")'
