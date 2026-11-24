# The per-project allow list: Codex asks to run "npm test -- --runInBand"; the rule "npm test" approves it automatically.
fresh <<J
{"current":"c1","tabs":["c1"],"settings":{"allow_rules":{"c:\\\\proj":["npm test"]}},
 "threads":[{"uid":"c1","title":"C","folder":"C:\\\\proj","mode":3,"provider":1,"session":"","model":"","has_messages":false,"created":$(now),"updated":$(now)}]}
J
rm -f "$W/proj/fake_codex_log.txt"
launch
composer "run the tests"
sleep 5; key alt+a; sleep 6   # the second request (a file edit) still asks
finish
check "the command was approved automatically" 'any("Approved automatically" in e.get("text","") for e in log("c1"))'
check "both requests were accepted in the end" 'read(W + "/proj/fake_codex_log.txt").count("\"decision\":\"accept\"") == 2'
