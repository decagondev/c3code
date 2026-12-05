# What Auto mode couldn't check (roadmap 106): Claude Code 2.1.337's result for a turn whose steps Auto mode refused
# without its safety check (`permission_denials` with `auto_mode_unchecked`, the result an error for that alone). The
# conversation says which steps didn't run and what to do, in plain words; the turn isn't said as failed, and Claude
# Code's own tag isn't shown. Read through the conversation's text, as a screen reader would.
fresh <<J
{"current":"a1","tabs":["a1"],"threads":[{"uid":"a1","title":"Alpha task","folder":"C:\\\\proj","mode":0,"provider":0,"session":"","model":"","created":$(now),"updated":$(now)}]}
J
rm -f "$W"/proj/acc_u*.json
probe() { (cd "$W/proj" && wine 'C:\c3\acc_probe.exe' "$@" </dev/null >/dev/null 2>&1); sleep 0.3; }
launch
sleep 3
composer "run the tests, unchecked"; sleep 6
probe 'C:\proj\acc_u1.json'
shot t159_auto_unchecked
finish
U='exec("def C(): return json.loads(read(W + \"/proj/acc_u1.json\") or \"{}\").get(\"conversation/value\", \"\")", globals())'
check "which steps didn't run, said plainly, with what to do" "$U"' or "Auto mode couldn\x27t check some of Claude Code\x27s steps, so they didn\x27t run: Bash (2 calls), Write. They weren\x27t judged unsafe. Auto mode\x27s check doesn\x27t run in this session: to run them, switch this thread to another mode." in C().replace("\r", "")'
check "the reply shown; the turn not said as failed, nor Claude Code's tag" "$U"' or ("I tried to run the tests but couldn\x27t." in C() and "Turn failed" not in C() and "[auto_mode_unchecked]" not in C() and "Done in" in C())'
