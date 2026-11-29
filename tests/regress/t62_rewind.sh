# Rewind to before a message: the files back as they were, a new thread from that point with the request ready again,
# and the agent going on from its own session up to there (roadmap 67a; it was given the conversation so far before).
source ./repo.sh
if ! make_repo; then echo "  skip  (no Git for Windows)"; return 0; fi
rm -f "$W/rtest/fake_claude_msgs.txt" "$W/rtest/fake_claude_args.txt"
fresh <<J
{"current":"r1","tabs":["r1"],"threads":[{"uid":"r1","title":"R","folder":"C:\\\\rtest","mode":0,"provider":0,"session":"","model":"","has_messages":false,"created":$(now),"updated":$(now)}]}
J
wait_ckpt() { local n=$1; for i in $(seq 1 40); do [ "$(grep -c '"c3":"checkpoint"' "$APP/threads/r1.jsonl" 2>/dev/null)" -ge "$n" ] && break; sleep 0.5; done; }
launch FAKE_STREAM_MS=300
composer "first change"; wait_ckpt 1
printf 'const port = 1111; // A\n' > "$W/rtest/app.js"
sleep 8
composer "second change"; wait_ckpt 2
printf 'const port = 2222; // B\n' > "$W/rtest/app.js"
sleep 8
palette "rewind to before the last turn"; sleep 2
key Return; sleep 5          # Yes
key Return; sleep 8          # send the request, as it was put back
finish
check "the files are back as they were before the second request" '"1111" in read(W + "/rtest/app.js") and "2222" not in read(W + "/rtest/app.js")'
check "a new thread from that point: the first request, not the second" 'any(t["title"].startswith("Rewound:") and any(e.get("c3")=="user" and e.get("text")=="first change" for e in log(t["uid"])) and sum(1 for e in log(t["uid"]) if e.get("c3")=="user" and e.get("text")=="second change") == 1 for t in j["threads"])'
check "it says what happened" 'any(t["title"].startswith("Rewound:") and any("Rewound from" in e.get("text","") for e in log(t["uid"])) for t in j["threads"])'
check "the agent went on from its own session, up to there (roadmap 67a), not from an account of it" '"--resume-session-at fake-a-" in read(W + "/rtest/fake_claude_args.txt") and "Earlier in this conversation" not in read(W + "/rtest/fake_claude_msgs.txt")'
