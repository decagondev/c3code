# Another model when Claude's fails (roadmap 90a): with none set (the default), a turn whose model fails ends with
# Claude Code's words, and the thread says where to choose another; "Another model when Claude's fails" in Ctrl+K lists
# None and Claude's models, and the choice is said and kept with c3code's settings; the next session is started with
# --fallback-model, and when its model fails Claude Code's words for the switch are said, for that turn.
fresh <<J
{"current":"a1","tabs":["a1"],"threads":[
 {"uid":"a1","title":"Alpha task","folder":"C:\\\\proj","mode":0,"provider":0,"session":"","model":"","model_sel":"claude-gone-1","created":$(now),"updated":$(now)}]}
J
rm -f "$W/proj/fake_claude_args.txt" "$W/proj/menu.txt" "$W/proj/menu_fb.txt"
launch FAKE_STEPS=1 FAKE_FAIL_MODEL=claude-gone-1 C3_TEST_MENU_DUMP='C:\proj\menu.txt'
sleep 3
composer "hello"; sleep 5
palette "another model when"; sleep 2
cp "$W/proj/menu.txt" "$W/proj/menu_fb.txt"
key Down; key Down; key Down; key Down; key Return; sleep 2      # (None, Opus, Opus 1M, Sonnet)
finish
launch FAKE_STEPS=1 FAKE_FAIL_MODEL=claude-gone-1
sleep 3
composer "again"; sleep 8
shot t148_fallback
finish
A='exec("def A(): return read(W + \"/proj/fake_claude_args.txt\").splitlines()\ndef I(): return [e.get(\"text\",\"\") for e in log(\"a1\") if e.get(\"c3\") == \"info\"]", globals())'
check "none set: the turn ends with Claude Code's words, and the thread says where to choose another" "$A"' or ("--fallback-model" not in A()[0] and any(e.get("type") == "result" and e.get("is_error") and "issue with the selected model (claude-gone-1)" in e.get("result","") for e in log("a1")) and any(x.startswith("Its model failed. \"Another model when Claude\x27s fails\" in Ctrl+K") for x in I()))'
check "Ctrl+K lists None (chosen) and Claude's models" '"*None: the turn stops, as it did" in read(W + "/proj/menu_fb.txt") and "Sonnet" in read(W + "/proj/menu_fb.txt") and "Default model" not in read(W + "/proj/menu_fb.txt")'
check "chosen: said, and kept with c3code's settings" "$A"' or (any(x.startswith("When Claude\x27s model fails (unavailable, not allowed, overloaded), a turn goes on with Sonnet.") for x in I()) and j["settings"].get("claude_fallback") == "sonnet")'
check "the next session is started with it; the switch is said in Claude Code's words, for that turn" "$A"' or ("--fallback-model sonnet" in A()[-1] and any(x == "Switched to sonnet because claude-gone-1 is not available. Only for this turn: your next message tries claude-gone-1 first." for x in I()) and sum(1 for e in log("a1") if e.get("type") == "result" and not e.get("is_error")) == 1)'
