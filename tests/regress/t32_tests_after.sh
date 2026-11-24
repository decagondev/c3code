# Proof of testing: with a test command set, each turn that changes files runs it; passed and failed both land in the thread.
source ./repo.sh
if ! make_repo; then echo "  skip  (no Git for Windows)"; return 0; fi
fresh <<J
{"current":"r1","tabs":["r1"],"threads":[{"uid":"r1","title":"R","folder":"C:\\\\rtest","mode":0,"provider":0,"session":"","model":"","has_messages":true,"created":$(now),"updated":$(now)}]}
J
wait_ckpt() { local n=$1; for i in $(seq 1 40); do [ "$(grep -c '"c3":"checkpoint"' "$APP/threads/r1.jsonl" 2>/dev/null)" -ge "$n" ] && break; sleep 0.5; done; }
launch FAKE_STREAM_MS=500
sleep 3; palette "set the test command"; sleep 1.5
typ "echo 3 passed"; key Return; sleep 1
composer "change the port"; wait_ckpt 1
printf 'const port = Number(process.env.PORT) || 3000;\nmodule.exports = port;\n' > "$W/rtest/app.js"
sleep 16
palette "test command for this project"; sleep 1.5
key ctrl+a; typ "echo 1 failing & exit /b 1"; key Return; sleep 1
composer "and again"; wait_ckpt 2; sleep 1.5   # a moment after the turn's snapshot, as an agent's edit would be
printf 'const port = Number(process.env.PORT ?? 8080);  // a different default\nmodule.exports = port;\n' > "$W/rtest/app.js"
sleep 16
finish
check "after the first change: tests passed" 'any(e.get("text","").startswith("Tests passed (echo 3 passed") for e in log("r1"))'
check "after the second: tests failed, as an error with the output" 'any(e.get("c3")=="error" and e.get("text","").startswith("Tests failed (echo 1 failing") and "1 failing" in e.get("text","") for e in log("r1"))'
