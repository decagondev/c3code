# Racing agents: Claude and Codex each get the task in their own worktree.
source ./repo.sh
if ! make_repo; then echo "  skip  (no Git for Windows)"; return 0; fi
fresh <<J
{"current":"r1","tabs":["r1"],"threads":[{"uid":"r1","title":"R","folder":"C:\\\\rtest","mode":0,"provider":0,"session":"","model":"","has_messages":true,"created":$(now),"updated":$(now)}]}
J
launch
sleep 3; palette "race agents"; sleep 2
typ "make the port configurable"; key Return; sleep 1.5
key Up; key Up; key Return
sleep 30
finish
check "two race threads, Claude and Codex" 'sorted(t["provider"] for t in j["threads"] if t["title"].startswith("Race 1")) == [0, 1]'
check "each in its own worktree" 'all(".worktrees" in t["folder"] for t in j["threads"] if t["title"].startswith("Race 1")) and len(os.listdir(W + "/rtest.worktrees")) == 2'
check "each got the task" 'all(any(e.get("c3")=="user" and "port configurable" in e.get("text","") for e in log(t["uid"])) for t in j["threads"] if t["title"].startswith("Race 1"))'
