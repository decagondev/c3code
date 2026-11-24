# Risk flags: a changed file holding a likely secret is flagged in the review panel; committing it is asked about first
# (the default answer is No, so Enter keeps it out of the commit).
source ./repo.sh
if ! make_repo; then echo "  skip  (no Git for Windows)"; return 0; fi
printf 'const key = "AKIAIOSFODNN7EXAMPLE";\nmodule.exports = key;\n' > "$W/rtest/aws.js"
fresh <<J
{"current":"r1","tabs":["r1"],"threads":[{"uid":"r1","title":"R","folder":"C:\\\\rtest","mode":0,"provider":0,"session":"","model":"","has_messages":true,"created":$(now),"updated":$(now)}]}
J
launch
sleep 3; palette "review changes"; sleep 4; key Down; sleep 2
shot t31_review
key Escape; sleep 1
palette "commit"; sleep 3; key ctrl+Return; sleep 3
key Return; sleep 3          # "Commit anyway?": No (the default)
finish
check "committing it was stopped" 'any(e.get("text","") == "Not committed: the change may contain a secret." for e in log("r1"))'
G='C:\Program Files\Git\cmd\git.exe'
HEADLOG=$(cd "$W/rtest" && wine "$G" -c safe.directory=* log --oneline 2>/dev/null | wc -l)
check "nothing was committed" "$HEADLOG == 1"
