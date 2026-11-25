# Watching CI: the first check fails, the agent gets it, its fix is committed and pushed when its turn ends, the next
# check passes, and the merge chip merges the pull request.
source ./repo.sh
if ! make_repo; then echo "  skip  (no Git for Windows)"; return 0; fi
G='C:\Program Files\Git\cmd\git.exe'
rm -rf "$W/rorigin.git"
(cd "$W" && wine "$G" -c safe.directory=* init -q --bare rorigin.git >/dev/null 2>&1)
(cd "$W/rtest" && wine "$G" -c safe.directory=* remote add origin 'C:\rorigin.git' >/dev/null 2>&1 && wine "$G" -c safe.directory=* push -q -u origin main >/dev/null 2>&1)
printf 'fake_*\n' >> "$W/rtest/.gitignore"
rm -f "$W/rtest/fake_gh_ci_count.txt" "$W/rtest/fake_gh_log.txt" "$W/rtest/fake_claude_msgs.txt"
fresh <<J
{"current":"r1","tabs":["r1"],"settings":{"ci_watch_seconds":6},"threads":[{"uid":"r1","title":"R","folder":"C:\\\\rtest","mode":0,"provider":0,"session":"","model":"","has_messages":true,"created":$(now),"updated":$(now)}]}
J
launch FAKE_GH_CI=fail_then_pass FAKE_STREAM_MS=400
sleep 3; palette "watch ci"
for i in $(seq 1 40); do grep -q "fix attempt 1" "$APP/threads/r1.jsonl" 2>/dev/null && break; sleep 0.5; done
printf 'const port = Number(process.env.PORT) || 3000;\nmodule.exports = port;\n' > "$W/rtest/app.js"   # the agent's fix
for i in $(seq 1 60); do (cd "$W/rorigin.git" && wine "$G" -c safe.directory=* log --oneline main 2>/dev/null) | grep -q "Fix failing CI checks (attempt 1" && break; sleep 1; done   # its fix, pushed (Wine's git can be slow: wait for it, not a fixed time)
sleep 10                   # the next check (every 6s) passes
click 460 670; sleep 6     # "Merge the pull request"
finish
ORIGIN_LOG=$(cd "$W/rorigin.git" && wine "$G" -c safe.directory=* log --oneline main 2>/dev/null)
check "the agent got the failing log" '"expected 3000, got NaN" in read(W + "/rtest/fake_claude_msgs.txt")'
check "its fix was committed and pushed" '"Fix failing CI checks (attempt 1" in """'"$ORIGIN_LOG"'"""'
check "the next check passed, and the merge chip merged it" '"pr merge" in read(W + "/rtest/fake_gh_log.txt") and any(e.get("text","").startswith("Merged") for e in log("r1"))'
