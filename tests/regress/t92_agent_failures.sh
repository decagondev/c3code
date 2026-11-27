# When an agent fails, say why (roadmap 32): a turn whose agent stops says how (its exit code and its error, not the
# stack), and what fixes it, and its trace is written with how (roadmap 41); one that fails to start says that, with the sign-in to fix it. Claude Code's sign-in
# (`claude auth status`, Claude Code 2.1.318), ending within a week: first in everything that needs you, said to a screen
# reader, and in the doctor.
EXP=$(python3 -c "import datetime; print((datetime.datetime.now(datetime.timezone.utc)+datetime.timedelta(days=5)).strftime('%Y-%m-%dT%H:%M:%S.000Z'))")
fresh <<J
{"current":"a1","tabs":["a1"],"threads":[
 {"uid":"a1","title":"Alpha task","folder":"C:\\\\proj","mode":0,"provider":0,"session":"","model":"","created":$(now),"updated":$(now)}]}
J
rm -f "$W"/proj/acc*.json
probe() { (cd "$W/proj" && wine 'C:\c3\acc_probe.exe' "$@" </dev/null >/dev/null 2>&1); sleep 0.3; }
launch FAKE_AUTH_JSON="{\"loggedIn\": true, \"authMethod\": \"claude.ai\", \"loginExpiresAt\": \"$EXP\"}" FAKE_DIE_MID_TURN="write failed: ENOSPC: no space left on device, write"
sleep 3
probe 'C:\proj\acc1.json'
composer "tidy up"; sleep 5
key ctrl+shift+a; sleep 1.5
probe 'C:\proj\acc2.json'
shot t92_agent_failures
key Escape; sleep 0.5
finish
launch FAKE_AUTH_JSON='{"loggedIn": false, "authMethod": "none"}' FAKE_FAIL_START="Error: Invalid API key · Please run /login"
sleep 2
composer "again"; sleep 4
key ctrl+k; sleep 0.8; typ "Agent doctor"; sleep 0.8; key Return; sleep 8
finish
A='exec("def A(n): return json.loads(read(W + \"/proj/acc\" + str(n) + \".json\"))", globals())'
check "a turn whose agent stops: its exit code and its error in the thread" 'any(e.get("c3") == "error" and e.get("text","").startswith("Claude stopped (exit code 1): write failed: ENOSPC: no space left on device") for e in log("a1"))'
check "and in the turn's trace: written, failed, with how it ended (roadmap 41)" 'any("Claude stopped (exit code 1): write failed: ENOSPC" in l and "invoke_agent claude" in l for f in __import__("glob").glob(APP + "/traces/*.jsonl") for l in open(f))'
check "and what fixes it" 'any(e.get("c3") == "info" and "The disk is full" in e.get("text","") for e in log("a1"))'
check "an agent that fails to start: said so, its error and not its stack, and the sign-in" 'any(e.get("c3") == "error" and e.get("text","") == "Claude failed to start (exit code 1): Invalid API key \u00b7 Please run /login" for e in log("a1")) and any("claude auth login" in e.get("text","") and e.get("c3") == "info" for e in log("a1")) and not any("cli.js" in e.get("text","") for e in log("a1"))'
check "the sign-in, ending within a week: said to a screen reader" "$A"' or "Sign in to Claude Code again soon: claude auth login" in A(1)["announcer"]["name"] + " | " + A(1)["announcer"]["desc"]'
check "and first in everything that needs you" "$A"' or (lambda l: l["items"] and l["items"][0]["name"].startswith("Sign in to Claude Code again soon") and "ends between" in l["items"][0]["name"] and "Enter signs in to Claude Code" in l["items"][0]["desc"])(A(2)["C3Inbox/list"])'
check "the doctor: Claude Code's sign-in" '"- Claude Code\x27s sign-in: **Sign in to Claude Code: claude auth login" in read(APP + "/doctor.md")'
