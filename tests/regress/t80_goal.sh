# Goals (features/goal.c, work/goal_core, roadmap 19a): a goal in its own worktree; each turn's PROGRESS and MILESTONE
# lines in its journal; the definition of done after each turn (it fails after the first, passes after the second, though
# the agent says GOAL DONE both times); a checkpoint per turn; the report; going back to a checkpoint.
GITEXE="$W/Program Files/Git/cmd/git.exe"
if [ ! -f "$GITEXE" ]; then echo "  skip  (no Git for Windows in the Wine prefix)"; return 0; fi
G() { wine 'C:\Program Files\Git\cmd\git.exe' -c safe.directory=* -c user.name=t -c user.email=t@t "$@" >/dev/null 2>&1; }
R="$W/goalt"; rm -rf "$R" "$W/goalt.worktrees"; mkdir -p "$R/.c3code"; printf 'fake_*\nreply.txt\n' > "$R/.gitignore"
printf '{"checks":[{"name":"two-turns","run":"check.bat","timeout":60}]}\n' > "$R/.c3code/done.json"
printf '@echo off\r\nset n=0\r\nfor %%%%f in (work_claude_*.txt) do set /a n+=1\r\nif %%n%% GEQ 2 exit /b 0\r\necho only %%n%% turns of work so far\r\nexit /b 1\r\n' > "$R/check.bat"
(cd "$R" && G init -q -b main && G config user.name t && G config user.email t@t && G add -A && G commit -q -m init)
printf 'Worked on it.\nPROGRESS: wrote another part of the importer\nMILESTONE: a part of the importer works\nGOAL DONE\n' > "$R/reply.txt"
fresh <<J
{"current":"q1","tabs":["q1"],"threads":[{"uid":"q1","title":"Goal base","folder":"C:\\\\goalt","mode":0,"provider":0,"session":"","model":"","created":$(now),"updated":$(now)}]}
J
launch 'FAKE_REPLY_FILE=C:\goalt\reply.txt' FAKE_WRITE=1 FAKE_STEPS=1
sleep 3; palette "work toward a goal"; sleep 1.5
typ "Importer"; key Tab; typ "Make the importer handle every format"; sleep 0.3
shot t80_goal_dialog
key ctrl+Return; sleep 30
palette "goal: back to a checkpoint"; sleep 1.5
key ctrl+a; typ "1"; key Return; sleep 2
shot t80_goal
finish
GT=$(python3 -c "
import json; j=json.load(open('$APP/index.json'))
print([t['uid'] for t in j['threads'] if t['title'].startswith('Goal: Importer')][0])" 2>/dev/null)
check "the goal ran in its own worktree, a fresh session each turn, with its prompt and journal" 'any("You\x27re working toward a goal over many turns (this is turn 2, in a fresh session" in e.get("text","") and "wrote another part of the importer" in e.get("text","") for e in log("'"$GT"'"))'
check "the definition of done after each turn: failing after the first (though it said GOAL DONE), passing after the second" 'any("Definition of done: 0 of 1 pass" in e.get("text","") for e in log("'"$GT"'")) and any("Definition of done: 1 of 1 pass" in e.get("text","") for e in log("'"$GT"'")) and any("Loop finished after 2 iterations" in e.get("text","") for e in log("'"$GT"'"))'
check "a milestone each turn, and a checkpoint each turn" 'sum("Milestone: a part of the importer works" in e.get("text","") for e in log("'"$GT"'")) == 2 and any("Checkpoint 2:" in e.get("text","") for e in log("'"$GT"'"))'
check "the report: done after 2 turns, its milestones, its checkpoint (the one it went back to)" 'any("# Goal: Importer" in open(f).read() and "**done** after 2 turns" in open(f).read() and "- a part of the importer works (turn 2" in open(f).read() and "1. `" in open(f).read() and "2. `" not in open(f).read() for f in __import__("glob").glob(APP + "/goals/goal-*.md"))'
check "back to checkpoint 1: the second turn's work is gone from its worktree" 'len(__import__("glob").glob("'"$W"'/goalt.worktrees/*/work_claude_*.txt")) == 1 and any("Back at checkpoint 1" in e.get("text","") for e in log("'"$GT"'"))'
