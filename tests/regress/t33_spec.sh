# A living spec: the next item goes to the agent; a spec loop runs until every item in SPEC.md is ticked.
source ./repo.sh
if ! make_repo; then echo "  skip  (no Git for Windows)"; return 0; fi
printf '# Spec\n\n## Requirements\n\n- [x] Read the port from PORT\n- [ ] Validate the port number\n- [ ] Log the port on start\n' > "$W/rtest/SPEC.md"
rm -f "$W/rtest/fake_claude_msgs.txt"
fresh <<J
{"current":"r1","tabs":["r1"],"threads":[{"uid":"r1","title":"R","folder":"C:\\\\rtest","mode":0,"provider":0,"session":"","model":"","has_messages":true,"created":$(now),"updated":$(now)}]}
J
launch FAKE_STREAM_MS=300
sleep 3; palette "work on the next spec item"; sleep 10
palette "work through the spec"; sleep 12
printf '# Spec\n\n## Requirements\n\n- [x] Read the port from PORT\n- [x] Validate the port number\n- [x] Log the port on start\n' > "$W/rtest/SPEC.md"   # the agents ticked them off
sleep 20
finish
check "the next item went to the agent" '"Validate the port number" in read(W + "/rtest/fake_claude_msgs.txt")'
check "the spec loop ran" 'any(t["title"].startswith("Spec") or any("Working through the spec" in e.get("text","") for e in log(t["uid"])) for t in j["threads"])'
check "and finished when every item was ticked" 'any("every spec item is done" in e.get("text","") for t in j["threads"] for e in log(t["uid"]))'
