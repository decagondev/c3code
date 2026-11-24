# Handoff notes (features/handoff.c, roadmap 17): "Write a handoff…", for Bo; a hidden helper writes the four parts;
# the handoff is saved in the data folder's handoffs with the thread and its commit linked, said in the thread.
GITEXE="$W/Program Files/Git/cmd/git.exe"
if [ ! -f "$GITEXE" ]; then echo "  skip  (no Git for Windows in the Wine prefix)"; return 0; fi
G() { wine 'C:\Program Files\Git\cmd\git.exe' -c safe.directory=* -c user.name=t -c user.email=t@t "$@" >/dev/null 2>&1; }
R="$W/htest"; rm -rf "$R"; mkdir -p "$R"; printf 'fake_*\nhandoff.txt\n' > "$R/.gitignore"
(cd "$R" && G init -q -b main && G add -A && G commit -q -m init && printf 'x\n' > a.txt && G add -A && G commit -q -m 'Check the session cookie')
printf '## What was done\nThe session cookie is checked in auth.c.\n\n## Decisions\nKept the old tokens.\n\n## Open questions\nNone.\n\n## Next steps\n1. Ship it.\n' > "$R/handoff.txt"
fresh <<J
{"current":"h1","tabs":["h1"],"threads":[{"uid":"h1","title":"Fix login","folder":"C:\\\\htest","mode":0,"provider":0,"session":"","model":"","has_messages":true,"created":$(( $(now) - 600 )),"updated":$(now)}]}
J
python3 -c "
import json
L=[{'c3':'user','text':'fix the login'},{'type':'assistant','message':{'content':[{'type':'text','text':'Fixed: the session cookie is checked now.'}]}},{'type':'result','subtype':'success','duration_ms':900}]
open('$APP/threads/h1.jsonl','w').write(''.join(json.dumps(x)+'\n' for x in L))"
launch FAKE_REPLY_FILE=handoff.txt
sleep 3; palette "write a handoff"; sleep 1.5
typ "Bo"; key Return; sleep 12
shot t77_handoff
finish
HF=$(ls "$APP/handoffs/" 2>/dev/null | head -1)
check "the handoff is saved, named for what and whom" '"'"$HF"'".endswith("-fix-login-for-bo.md")'
check "its four parts from the helper, the thread and its commit linked" 'all(x in read(APP + "/handoffs/'"$HF"'") for x in ["# Handoff: Fix login", " to Bo", "Kept the old tokens.", "1. Ship it.", "- Fix login (thread ", "Check the session cookie"])'
check "said in the thread, where it is" 'any("Handoff written for Bo" in e.get("text","") for e in log("h1"))'
check "the helper thread is gone" '[t["uid"] for t in j["threads"]] == ["h1"]'
