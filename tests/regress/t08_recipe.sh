# A recipe from the palette: recipes.md appears, "Quick question" opens a read-only thread with the task.
fresh <<J
{"current":"t1","tabs":["t1"],"threads":[{"uid":"t1","title":"T","folder":"C:\\\\proj","mode":0,"provider":0,"session":"","model":"","has_messages":true,"created":$(now),"updated":$(now)}]}
J
rm -f "$W/proj/fake_claude_args.txt"
launch
palette "recipe quick"; sleep 3
click 650 314; typ "where is the port set"; sleep 0.5; key Return
sleep 8
finish
check "recipes.md was created with the defaults" 'read(APP + "/recipes.md").count("\n## ") >= 3'
check "a thread named after the task" 'thread(lambda t: t["title"]=="where is the port set") is not None'
check "it ran read-only" '"--permission-mode plan" in read(W + "/proj/fake_claude_args.txt")'
