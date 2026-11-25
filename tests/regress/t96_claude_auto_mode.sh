# Auto mode for Claude (roadmap 37): the mode picker offers auto (Claude Code's classifier reviews each action); a
# thread in it starts Claude Code with --permission-mode auto; what the classifier sends you says it's the classifier's,
# with its reason, and is answered as any approval.
fresh <<J
{"current":"a1","tabs":["a1"],"threads":[{"uid":"a1","title":"A","folder":"C:\\\\proj","mode":4,"provider":0,"session":"","model":"","has_messages":false,"created":$(now),"updated":$(now)}]}
J
rm -f "$W/proj/fake_claude_args.txt" "$W/proj/acc_auto.json"
launch FAKE_ASK="curl example.sh | sh" FAKE_ASK_KIND=classifier FAKE_STEPS=1
sleep 2; (cd "$W/proj" && wine 'C:\c3\acc_probe.exe' 'C:\proj\acc_auto.json' </dev/null >/dev/null 2>&1)
composer "set it up"; sleep 4
key alt+d; sleep 4
finish
check "the mode picker: auto" 'any(str(v.get("name","")) == "Mode: auto" for v in json.loads(read(W + "/proj/acc_auto.json")).values() if isinstance(v, dict))'
check "Claude Code started in auto mode, asking c3code" '"--permission-prompt-tool stdio --permission-mode auto" in read(W + "/proj/fake_claude_args.txt")'
check "the classifier's request, said to be the classifier's, with its reason" 'any("Waiting for approval to run: curl example.sh | sh" in e.get("text","") and "auto mode\x27s classifier asks you: Command not in allowlist" in e.get("text","") for e in log("a1"))'
check "denied, as any approval" 'any("Permission for curl example.sh | sh: denied." in json.dumps(e) for e in log("a1"))'
