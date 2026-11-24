# Codex: two approvals in the first turn, answered with Alt+A.
fresh <<J
{"current":"c1","tabs":["c1"],"threads":[{"uid":"c1","title":"C","folder":"C:\\\\proj","mode":3,"provider":1,"session":"","model":"","has_messages":false,"created":$(now),"updated":$(now)}]}
J
rm -f "$W/proj/fake_codex_log.txt"
launch
composer "do the task"
sleep 4; (cd "$W/proj" && wine 'C:\c3\acc_probe.exe' 'C:\proj\acc_appr.json' </dev/null >/dev/null 2>&1)   # what a screen reader was told (roadmap 30a)
key alt+a; sleep 3; key alt+a; sleep 6
finish
check "two approvals were accepted" 'read(W + "/proj/fake_codex_log.txt").count("\"decision\":\"accept\"") == 2'
check "the turn finished" 'any(e.get("c3")=="done" for e in log("c1"))'
check "a screen reader was told it needs approval (the announcer)" 'json.loads(read(W + "/proj/acc_appr.json"))["announcer"]["name"].startswith("do the task: Codex needs approval")'
