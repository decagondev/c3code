# A race step in an agent team (features/team.c, work/team_core, roadmap 18c): "agent: claude, codex": each tries it in
# its own worktree; the judge picks Codex's; its work lands and merges, Claude's goes; the task after it starts from it.
GITEXE="$W/Program Files/Git/cmd/git.exe"
if [ ! -f "$GITEXE" ]; then echo "  skip  (no Git for Windows in the Wine prefix)"; return 0; fi
G() { wine 'C:\Program Files\Git\cmd\git.exe' -c safe.directory=* -c user.name=t -c user.email=t@t "$@" >/dev/null 2>&1; }
R="$W/racet"; rm -rf "$R" "$W/racet.worktrees"; mkdir -p "$R"; printf 'fake_*\nplan.txt\n' > "$R/.gitignore"; printf 'start\n' > "$R/README.md"
(cd "$R" && G init -q -b main && G config user.name t && G config user.email t@t && G add -A && G commit -q -m init)
printf 'WINNER: 2\nCodex kept it smaller.\n\n## fix: Fix the bug\nagent: claude, codex\nafter: -\nFix it.\n\n## docs: Write it up\nagent: claude\nafter: fix\nDocument it.\n' > "$R/plan.txt"
fresh <<J
{"current":"r1","tabs":["r1"],"threads":[{"uid":"r1","title":"Race base","folder":"C:\\\\racet","mode":0,"provider":0,"session":"","model":"","created":$(now),"updated":$(now)}]}
J
launch FAKE_REPLY_FILE=plan.txt FAKE_WRITE=1 FAKE_STEPS=1
sleep 3; palette "agent team"; sleep 1.5
typ "Fix the bug"; key Return; sleep 8
palette "review the agent team"; sleep 2
key ctrl+Return; sleep 35
shot t79_team_race
finish
check "the race step: a thread per agent" 'sorted(t["provider"] for t in j["threads"] if t["title"].startswith("Team \u00b7 fix (")) == [0, 1]'
check "the judge picked Codex's, and said why" 'any("\"fix\": codex won: Codex kept it smaller." in e.get("text","") for e in log("r1"))'
check "the winner's work merged into the project, the other's didn't; docs started from it" '__import__("glob").glob("'"$R"'/work_codex_*.txt") and len(__import__("glob").glob("'"$R"'/work_claude_*.txt")) == 1 and any("already in this folder: \"fix\"" in e.get("text","") for t in j["threads"] if t["title"].startswith("Team \u00b7 docs") for e in log(t["uid"]))'
check "said: 2 of 2 tasks landed; the worktrees are gone" 'any("2 of 2 tasks landed" in e.get("text","") for e in log("r1")) and not __import__("glob").glob("'"$W"'/racet.worktrees/team-*")'
