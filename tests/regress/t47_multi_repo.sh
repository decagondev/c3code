# A thread in several repositories: Claude is launched with --add-dir; another agent gets the folders in its first
# message; the attached folders are saved with the thread.
mkdir -p "$W/proj2"
rm -f "$W/proj/fake_claude_args.txt"
fresh <<J
{"current":"t1","tabs":["t1","c1"],"threads":[
 {"uid":"t1","title":"T","folder":"C:\\\\proj","extra_dirs":"C:\\\\proj2","mode":0,"provider":0,"session":"","model":"","has_messages":false,"created":$(now),"updated":$(now)},
 {"uid":"c1","title":"C","folder":"C:\\\\proj","extra_dirs":"C:\\\\proj2","mode":3,"provider":1,"session":"","model":"","has_messages":false,"created":$(now),"updated":$(now)}]}
J
launch
composer "touch both repos"; sleep 8
key ctrl+2; sleep 1
composer "touch both repos too"; sleep 4; key alt+a; sleep 2; key alt+a; sleep 4
finish
check "Claude was launched with --add-dir" '"--add-dir \"C:\\proj2\"" in read(W + "/proj/fake_claude_args.txt")'
check "Codex got the other repository in its first message" 'any(e.get("c3")=="user" for e in log("c1")) and "C:\\\\proj2" in read(W + "/proj/fake_codex_log.txt")'
check "the attached folders were saved" 'all(t.get("extra_dirs") == "C:\\proj2" for t in j["threads"])'
