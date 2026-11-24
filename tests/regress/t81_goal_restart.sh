# A goal goes on after a restart (features/goal.c, work/loops.c): closed mid-goal, c3code comes back and the goal carries
# on by itself, in a fresh session, its journal intact (a loop of another kind comes back paused).
GITEXE="$W/Program Files/Git/cmd/git.exe"
if [ ! -f "$GITEXE" ]; then echo "  skip  (no Git for Windows in the Wine prefix)"; return 0; fi
G() { wine 'C:\Program Files\Git\cmd\git.exe' -c safe.directory=* -c user.name=t -c user.email=t@t "$@" >/dev/null 2>&1; }
R="$W/goalr"; rm -rf "$R" "$W/goalr.worktrees"; mkdir -p "$R/.c3code"; printf 'fake_*\nreply.txt\n' > "$R/.gitignore"
printf '{"checks":[{"name":"never","run":"exit 1","timeout":60}]}\n' > "$R/.c3code/done.json"
(cd "$R" && G init -q -b main && G config user.name t && G config user.email t@t && G add -A && G commit -q -m init)
printf 'PROGRESS: chipped away at it\n' > "$R/reply.txt"
fresh <<J
{"current":"w1","tabs":["w1"],"threads":[{"uid":"w1","title":"Goal base","folder":"C:\\\\goalr","mode":0,"provider":0,"session":"","model":"","created":$(now),"updated":$(now)}]}
J
launch 'FAKE_REPLY_FILE=C:\goalr\reply.txt' FAKE_WRITE=1 FAKE_STEPS=1
sleep 3; palette "work toward a goal"; sleep 1.5
typ "Long one"; key Tab; typ "Keep chipping away"; key ctrl+Return; sleep 9
finish
GT=$(python3 -c "
import json; j=json.load(open('$APP/index.json'))
print([t['uid'] for t in j['threads'] if t['title'].startswith('Goal: Long one')][0])" 2>/dev/null)
BEFORE=$(python3 -c "
import json,sys; sys.path.insert(0,'.')
n=0
for l in open('$APP/threads/$GT.jsonl'):
    try: e=json.loads(l)
    except: continue
    n+=('Loop iteration' in e.get('text',''))
print(n)")
launch 'FAKE_REPLY_FILE=C:\goalr\reply.txt' FAKE_WRITE=1 FAKE_STEPS=1
sleep 12
shot t81_goal_restart
finish
check "after the restart it went on by itself, in a fresh session, from its journal" 'any("goes on after the restart, in a fresh session" in e.get("text","") for e in log("'"$GT"'")) and sum("Loop iteration" in e.get("text","") for e in log("'"$GT"'")) > '"${BEFORE:-0}"' and any("in a fresh session: what" in e.get("text","") and "chipped away at it" in e.get("text","") for e in log("'"$GT"'"))'
