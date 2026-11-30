# A turn's changes without git (roadmap 76a): in a folder that isn't a repository, the change summary after a turn
# comes from the agent: Claude Code's rewind_files dry run for the turn's own message, Codex's turn/diff/updated,
# counted; said as git's is ("1 file changed, +1 −0"), with the files. Not a link (there's no diff to open).
for d in ng1 ng2; do rm -rf "$W/$d"; mkdir -p "$W/$d"; : > "$W/$d/no_git_here"; done
fresh <<J
{"current":"a1","tabs":["a1","c1"],"threads":[
 {"uid":"a1","title":"Claude, no git","folder":"C:\\\\ng1","mode":0,"provider":0,"session":"","model":"","created":$(now),"updated":$(now)},
 {"uid":"c1","title":"Codex, no git","folder":"C:\\\\ng2","mode":1,"provider":1,"session":"","model":"","created":$(now),"updated":$(now)}]}
J
launch
sleep 3
composer "touch a file"; sleep 6
key ctrl+Tab; sleep 2
composer "edit the file"; sleep 6
shot t134_changes_without_git
finish
C='exec("def C(u): return [e for e in log(u) if e.get(\"c3\") == \"changes\"]", globals())'
check "Claude Code: its dry run for the turn's own message, as the turn ended" '"\"request_id\":\"c3-rwf-chg\"" in read(W + "/ng1/fake_claude_rewind.txt") and "\"dry_run\":true" in read(W + "/ng1/fake_claude_rewind.txt")'
check "Claude Code: said as git's is, with the file" "$C"' or [(c["text"], [f["path"] for f in c.get("files", [])], c.get("agent")) for c in C("a1")] == [("1 file changed, +1 \u22120", ["touched.txt"], True)]'
check "Codex: the turn's diff, counted, with the file" "$C"' or [(c["text"], [(f["path"], f.get("add"), f.get("del")) for f in c.get("files", [])]) for c in C("c1")] == [("1 file changed, +2 \u22121", [("app.js", 2, 1)])]'
