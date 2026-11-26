# Hooks that failed or blocked (roadmap 47a): Claude Code is started with --include-hook-events; a hook that blocked a
# step is said in the thread, with which hook, on what event, and its output; one that succeeded isn't.
fresh <<J
{"current":"a1","tabs":["a1"],"threads":[
 {"uid":"a1","title":"Alpha task","folder":"C:\\\\proj","mode":0,"provider":0,"session":"","model":"","created":$(now),"updated":$(now)}]}
J
rm -f "$W/proj/fake_claude_args.txt"
launch FAKE_HOOK=1 FAKE_STEPS=1
sleep 3
composer "commit it"; sleep 6
shot t105_hooks
finish
check "Claude Code started with its hook events" '"--include-hook-events" in read(W + "/proj/fake_claude_args.txt")'
check "a hook that blocked a step: said, with which, on what, and its output" 'any(e.get("c3") == "error" and e.get("text","") == "A PreToolUse hook (check-secrets) blocked a step: Refusing: .env would be committed." for e in log("a1"))'
check "one that succeeded: not said" 'not any("format" in e.get("text","") and "hook" in e.get("text","") for e in log("a1"))'
