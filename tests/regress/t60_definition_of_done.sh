# The definition of done: the repository's .c3code/done.json runs after a turn that changed files; a failure goes back
# to the agent on its own (fix_rounds), then stops and leaves it to you.
source ./repo.sh
if ! make_repo; then echo "  skip  (no Git for Windows)"; return 0; fi
mkdir -p "$W/rtest/.c3code"
printf '{"checks":[{"name":"tests","run":"echo all good"},{"name":"lint","run":"echo lint broke & exit /b 3"}],"fix_rounds":1}\n' > "$W/rtest/.c3code/done.json"
fresh <<J
{"current":"r1","tabs":["r1"],"threads":[{"uid":"r1","title":"R","folder":"C:\\\\rtest","mode":0,"provider":0,"session":"","model":"","has_messages":true,"created":$(now),"updated":$(now)}]}
J
wait_ckpt() { local n=$1; for i in $(seq 1 40); do [ "$(grep -c '"c3":"checkpoint"' "$APP/threads/r1.jsonl" 2>/dev/null)" -ge "$n" ] && break; sleep 0.5; done; }
launch FAKE_STREAM_MS=500
composer "tidy the port"; wait_ckpt 1
printf 'const port = 3001;\nmodule.exports = port;\n' > "$W/rtest/app.js"
wait_ckpt 2; sleep 1.5   # the agent's fix turn started on its own: it edits too
printf 'const port = 3002;\nmodule.exports = port;\n' > "$W/rtest/app.js"
sleep 18
finish
check "every check ran: the failure shown, with its output" 'any(e.get("c3")=="error" and e.get("text","").startswith("Not done yet:") and "\u2713 tests" in e["text"] and "\u2717 lint (exit 3)" in e["text"] and "lint broke" in e["text"] for e in log("r1"))'
check "handed back to the agent on its own, with the failure" 'any(e.get("c3")=="user" and "definition of done" in e.get("text","") and "lint broke" in e.get("text","") for e in log("r1"))'
check "said so: round 1 of 1" 'any("round 1 of 1" in e.get("text","") for e in log("r1"))'
check "then it stops: one hand-back only (no endless loop)" 'sum(1 for e in log("r1") if e.get("c3")=="user" and "definition of done" in e.get("text","")) == 1 and sum(1 for e in log("r1") if e.get("text","").startswith("Not done yet:")) == 2'
