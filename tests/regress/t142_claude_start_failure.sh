# Why Claude Code didn't start, from Claude Code (roadmap 84): c3code asks for the result (CLAUDE_CODE_STARTUP_FAILURE_RESULTS),
# and says its words and the fix; a folder it can't use keeps the thread's conversation, one it no longer has (the
# words before Claude Code 2.1.334, no reason) is forgotten, and the next message starts a new one.
fresh <<J
{"current":"a1","tabs":["a1"],"threads":[
 {"uid":"a1","title":"Alpha task","folder":"C:\\\\proj","mode":0,"provider":0,"session":"sess-old","model":"","created":$(now),"updated":$(now)}]}
J
rm -f "$W/proj/fake_claude_args.txt" "$W/proj/fake_startup_failure"
echo cwd_unavailable > "$W/proj/fake_startup_failure"
launch
sleep 3
composer "hello"; sleep 5
shot t142_claude_start_failure
cp "$APP/index.json" "$W/proj/index1.json"
echo resume_old > "$W/proj/fake_startup_failure"
composer "again"; sleep 5
cp "$APP/index.json" "$W/proj/index2.json"
rm -f "$W/proj/fake_startup_failure"
composer "third"; sleep 9
finish
R='exec("def R(): return [e for e in log(\"a1\") if e.get(\"type\") == \"result\"]", globals())'
I='exec("def I(): return [e.get(\"text\",\"\") for e in log(\"a1\") if e.get(\"c3\") in (\"info\", \"error\")]", globals())'
check "asked for: Claude Code's result says why it didn't start" "$R"' or R()[0].get("startup_failure_reason") == "cwd_unavailable"'
check "a folder it can't use: the conversation kept" 'next(t for t in json.load(open(W + "/proj/index1.json"))["threads"] if t["uid"] == "a1")["session"] == "sess-old"'
check "its words said once (not the stderr's guess as well)" "$I"' or not any("Claude Code stopped" in x or "failed to start" in x or "Couldn\x27t resume" in x for x in I())'
check "and drawn from its result, not said again as c3code's own" "$I"' or not any("didn\x27t start" in x or "turn failed" in x for x in I())'
check "one it no longer has: forgotten" 'next(t for t in json.load(open(W + "/proj/index2.json"))["threads"] if t["uid"] == "a1")["session"] == ""'
check "the next message: a new conversation, not a resume" 'read(W + "/proj/fake_claude_args.txt").strip().splitlines()[-1].find("--resume") < 0 and read(W + "/proj/fake_claude_args.txt").count("--resume") >= 2'
check "and it answers" "$R"' or R()[-1].get("is_error") is False or R()[-1].get("subtype") == "success"'
