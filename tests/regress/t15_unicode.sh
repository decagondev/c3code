# UTF-8 thread data: a non-ASCII title and folder survive saving, and the agent runs in the right (accented) folder.
mkdir -p "$W/projé"
rm -f "$W/projé/fake_claude_args.txt"
fresh <<J
{"current":"u1","tabs":["u1"],"threads":[{"uid":"u1","title":"Café ✓ ünïcode","folder":"C:\\\\projé","mode":0,"provider":0,"session":"","model":"","has_messages":true,"created":$(now),"updated":$(now)}]}
J
launch
composer "hello from an accented folder"
sleep 9
finish
check "the agent ran in C:\\projé" 'os.path.exists(W + "/projé/fake_claude_args.txt")'
check "the title round-tripped unchanged" 'thread(lambda t: t["uid"]=="u1")["title"] == "Café ✓ ünïcode"'
check "the folder round-tripped unchanged" 'thread(lambda t: t["uid"]=="u1")["folder"].endswith("projé")'
