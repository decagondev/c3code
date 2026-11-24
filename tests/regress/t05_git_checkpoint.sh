# Real git (Git for Windows in the prefix): a turn in a repo takes a checkpoint and summarises the changes.
GITEXE="$W/Program Files/Git/cmd/git.exe"
if [ ! -f "$GITEXE" ]; then echo "  skip  (no Git for Windows in the Wine prefix)"; return 0; fi
R="$W/rtest"; rm -rf "$R"; mkdir -p "$R"; printf 'const port = 3000;\n' > "$R/app.js"; printf 'fake_*\n' > "$R/.gitignore"
(cd "$R" && wine 'C:\Program Files\Git\cmd\git.exe' -c safe.directory=* init -q -b main >/dev/null 2>&1 \
  && wine 'C:\Program Files\Git\cmd\git.exe' -c safe.directory=* -c user.name=t -c user.email=t@t add -A >/dev/null 2>&1 \
  && wine 'C:\Program Files\Git\cmd\git.exe' -c safe.directory=* -c user.name=t -c user.email=t@t commit -q -m init >/dev/null 2>&1)
fresh <<J
{"current":"r1","tabs":["r1"],"threads":[{"uid":"r1","title":"R","folder":"C:\\\\rtest","mode":0,"provider":0,"session":"","model":"","has_messages":true,"created":$(now),"updated":$(now)}]}
J
launch FAKE_STREAM_MS=500   # a slower turn, so the edits land while it runs
sleep 3
composer "change the port"
for i in $(seq 1 40); do grep -q '"c3":"checkpoint"' "$APP/threads/r1.jsonl" 2>/dev/null && break; sleep 0.5; done   # edit after the "before" snapshot, as an agent would
printf 'const port = process.env.PORT;\n' > "$R/app.js"; printf 'new\n' > "$R/notes.txt"
sleep 10
finish
check "a checkpoint was recorded" 'any(e.get("c3")=="checkpoint" and len(e.get("commit",""))==40 for e in log("r1"))'
check "the change summary names both files" 'any(e.get("c3")=="changes" and "2 files" in e.get("text","") for e in log("r1"))'
