# Settings survive a restart: zoom (Ctrl+=) and grouping by project.
fresh <<J
{"current":"t1","tabs":["t1"],"threads":[{"uid":"t1","title":"T","folder":"C:\\\\proj","mode":0,"provider":0,"session":"","model":"","has_messages":false,"created":$(now),"updated":$(now)}]}
J
launch
click 700 400; key ctrl+equal; key ctrl+equal
finish
check "zoom was saved" 'j["settings"]["zoom"] > 100'
check "group by project is on by default" 'j["settings"].get("group_by_project", True)'
