# Suggested next steps: after a turn with untested changes and an open spec item, a chip offers both; picking the spec
# item sends it to the agent.
source ./repo.sh
if ! make_repo changed; then echo "  skip  (no Git for Windows)"; return 0; fi
printf '{"name":"app","scripts":{"test":"node test.js"}}\n' > "$W/rtest/package.json"
printf '# Spec\n\n- [x] Make the port configurable\n- [ ] Add a health check\n' > "$W/rtest/SPEC.md"
fresh <<J
{"current":"r1","tabs":["r1"],"threads":[{"uid":"r1","title":"R","folder":"C:\\\\rtest","mode":0,"provider":0,"session":"","model":"","has_messages":true,"created":$(now),"updated":$(now)}]}
J
launch
sleep 3; composer "tidy up app.js"; sleep 12
shot t53_chip
click 460 670; sleep 1.5
key Down; key Down; key Return; sleep 8
finish
check "the spec's next item went to the agent from the chip" 'sum(1 for e in log("r1") if e.get("c3")=="user") == 2 and any(e.get("c3")=="user" and "Add a health check" in e.get("text","") for e in log("r1"))'
