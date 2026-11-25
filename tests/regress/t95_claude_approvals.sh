# Claude asks you (roadmap 36a): Claude Code started with --permission-prompt-tool stdio asks c3code before running a
# command it isn't allowed; the desktop shows it as any agent's approval, with why it asks; Alt+A allows it (its input
# sent back), Alt+Y allows it with Claude Code's own suggested rule, Alt+D denies it; a request Claude withdraws goes.
fresh <<J
{"current":"a1","tabs":["a1"],"threads":[{"uid":"a1","title":"A","folder":"C:\\\\proj","mode":0,"provider":0,"session":"","model":"","has_messages":false,"created":$(now),"updated":$(now)}]}
J
rm -f "$W/proj/in.log" "$W/proj/fake_claude_args.txt"
launch FAKE_ASK="npm test" FAKE_STEPS=1 FAKE_INPUT_LOG='C:\proj\in.log'
composer "run the tests"; sleep 4
(cd "$W/proj" && wine 'C:\c3\acc_probe.exe' 'C:\proj\acc_ask.json' </dev/null >/dev/null 2>&1)
key alt+a; sleep 4
composer "again, always"; sleep 4
key alt+y; sleep 4
composer "and deny it"; sleep 4
key alt+d; sleep 4
finish
launch FAKE_ASK="rm -rf build" FAKE_ASK_WITHDRAW=2500 FAKE_STEPS=1
composer "clean up"; sleep 7
finish
check "Claude was started so it asks c3code" '"--permission-prompt-tool stdio" in read(W + "/proj/fake_claude_args.txt")'
check "its request shown as an approval, with why it asks" 'any("Waiting for approval to run: npm test" in e.get("text","") and "Command not in allowlist" in e.get("text","") for e in log("a1"))'
check "a screen reader was told it needs approval" 'json.loads(read(W + "/proj/acc_ask.json"))["announcer"]["name"].startswith("run the tests: Claude needs approval")'
IN='exec("L = read(W + \"/proj/in.log\")", globals())'
said() { echo "any(\"$1\" in json.dumps(e, ensure_ascii=False) for e in log(\"a1\"))"; }
check "Allow: allowed, its input sent back" "$IN"' or ('"$(said 'Permission for npm test: allowed.')"' and "\"behavior\":\"allow\",\"updatedInput\":{\"command\":\"npm test\",\"description\":\"runs it\"}}" in L)'
check "Always: allowed with Claude Code's own rule, said so" "$IN"' or ('"$(said 'allowed with its rule')"' and "\"updatedPermissions\":[{\"type\":\"addRules\"" in L and '"$(said "own rule for it added")"')'
check "Deny: denied" "$IN"' or ('"$(said 'Permission for npm test: denied.')"' and "\"behavior\":\"deny\",\"message\":\"The user declined this.\"" in L)'
check "a request Claude withdraws goes away, said" "$(said 'Claude no longer needs that approval.') and $(said 'Permission for rm -rf build: withdrawn.')"
check "c3code quitting isn't an agent that failed" "not $(said 'stopped (exit code')"
