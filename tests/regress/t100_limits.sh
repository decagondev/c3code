# Limits and retries, said (roadmap 42a): while Claude Code retries an API error, the working line says so (and a screen
# reader is told once); a usage limit's warning is said in the thread once per limit and window; a limit reached is said
# there as an error, and is first in everything that needs you, with when it resets.
fresh <<J
{"current":"a1","tabs":["a1"],"threads":[
 {"uid":"a1","title":"Alpha task","folder":"C:\\\\proj","mode":0,"provider":0,"session":"","model":"","created":$(now),"updated":$(now)}]}
J
rm -f "$W"/proj/acc_l*.json
probe() { (cd "$W/proj" && wine 'C:\c3\acc_probe.exe' "$@" </dev/null >/dev/null 2>&1); sleep 0.3; }
launch FAKE_RETRY=9000 FAKE_LIMIT=warning FAKE_STEPS=1
sleep 3
composer "go"; sleep 5                  # (past the moment to undo sending it)
probe 'C:\proj\acc_l1.json'
shot t100_retry
sleep 11
composer "again"; sleep 8
finish
launch FAKE_LIMIT=reached FAKE_STEPS=1
sleep 3
composer "more"; sleep 3
key ctrl+shift+a; sleep 1.5
probe 'C:\proj\acc_l2.json'
shot t100_limits
key Escape; sleep 0.5
finish
A='exec("def A(n): return json.loads(read(W + \"/proj/acc_l\" + str(n) + \".json\"))", globals())'
check "a retry: a screen reader is told, once, with why" "$A"' or A(1)["announcer"]["name"] == "go: Retrying, 2 of 10, in 8s: the API is overloaded (529)."'
check "a limit's warning in the thread" 'any(e.get("c3") == "info" and e.get("text","").startswith("Claude has used 86% of its 5-hour limit. It resets at ") for e in log("a1"))'
check "and said once, not each turn" 'sum(1 for e in log("a1") if "86% of its 5-hour limit" in e.get("text","")) == 1'
check "a limit reached: in the thread, with when it resets" 'any(e.get("c3") == "error" and e.get("text","").startswith("Claude\x27s weekly limit is reached, so it can\x27t go on until then. It resets at ") and "(in 3 h)" in e.get("text","") for e in log("a1"))'
check "and first in everything that needs you" "$A"' or (lambda l: l["items"] and l["items"][0]["name"].startswith("Claude\x27s weekly limit is reached") and "waits until then" in l["items"][0]["desc"])(A(2)["C3Inbox/list"])'
