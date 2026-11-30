# Agent teams across agents (features/team.c, roadmap 18a): a goal; the planner's plan (core for Claude, then tests for
# Codex, after core) reviewed and started; each in its own worktree; core lands on the team's branch, tests starts from
# it; at the end the team's branch merges into the project, the worktrees go.
GITEXE="$W/Program Files/Git/cmd/git.exe"
if [ ! -f "$GITEXE" ]; then echo "  skip  (no Git for Windows in the Wine prefix)"; return 0; fi
G() { wine 'C:\Program Files\Git\cmd\git.exe' -c safe.directory=* -c user.name=t -c user.email=t@t "$@" >/dev/null 2>&1; }
R="$W/teamt"; rm -rf "$R" "$W/teamt.worktrees"; mkdir -p "$R"; printf 'fake_*\nplan.txt\n' > "$R/.gitignore"; printf 'start\n' > "$R/README.md"
(cd "$R" && G init -q -b main && G config user.name t && G config user.email t@t && G add -A && G commit -q -m init)
printf 'Here is the plan.\n\n## core: Write the core\nagent: claude\nafter: -\nWrite it.\n\n## tests: Test the core\nagent: codex\nafter: core\nTest it.\n' > "$R/plan.txt"
fresh <<J
{"current":"g1","tabs":["g1"],"threads":[{"uid":"g1","title":"Team base","folder":"C:\\\\teamt","mode":0,"provider":0,"session":"","model":"","created":$(now),"updated":$(now)}]}
J
launch FAKE_REPLY_FILE=plan.txt FAKE_WRITE=1 FAKE_STEPS=1
sleep 3; palette "agent team"; sleep 1.5
typ "Split the work"; key Return; sleep 8
palette "review the agent team"; sleep 2
shot t78_plan
key ctrl+Return; sleep 10
for i in $(seq 1 110); do grep -q "tasks landed" "$APP/threads/g1.jsonl" 2>/dev/null && break; sleep 1; done   # (until the team says how it ended, not a fixed wait: seen short at v2.08 and v2.25)
sleep 2
shot t78_agent_team
finish
check "the planner's plan was ready, and the team started" 'any("plan is ready: 2 tasks" in e.get("text","") for e in log("g1")) and any("The agent team started: 2 tasks" in e.get("text","") for e in log("g1"))'
check "a thread per task, each with its agent" 'sorted((t["title"], t["provider"]) for t in j["threads"] if t["title"].startswith("Team \u00b7")) == [("Team \u00b7 core: Write the core", 0), ("Team \u00b7 tests: Test the core", 1)]'
check "tests started from core's work (it was in its folder)" 'any("already in this folder: \"core\"" in e.get("text","") for t in j["threads"] if t["title"].startswith("Team \u00b7 tests") for e in log(t["uid"]))'
check "the team's branch merged into the project: both agents' work, each task a commit" '__import__("glob").glob("'"$R"'/work_claude_*.txt") and __import__("glob").glob("'"$R"'/work_codex_*.txt")'
check "said in the thread: merged, 2 of 2 landed; the worktrees are gone" 'any("2 of 2 tasks landed" in e.get("text","") for e in log("g1")) and not __import__("glob").glob("'"$W"'/teamt.worktrees/team-*")'
