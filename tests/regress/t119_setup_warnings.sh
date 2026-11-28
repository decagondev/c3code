# The agents' warnings about their own setup (roadmap 63a): Claude Code's notification messages (a low one as a notice,
# a high one as a warning); Codex's configWarning (the file and its line), windows/worldWritableWarning (the folders)
# and guardianWarning; each said in the thread as it comes, without the agent's name twice.
fresh <<J
{"current":"a1","tabs":["a1","c1"],"threads":[
 {"uid":"a1","title":"Alpha task","folder":"C:\\\\proj","mode":0,"provider":0,"session":"","model":"","created":$(now),"updated":$(now)},
 {"uid":"c1","title":"Codex task","folder":"C:\\\\proj","mode":1,"provider":1,"session":"","model":"","created":$(now),"updated":$(now)}]}
J
launch FAKE_WARNINGS=1 FAKE_STEPS=1
sleep 3
composer "hello"; sleep 5
key ctrl+Tab; sleep 2
composer "edit the file"; sleep 5
shot t119_setup_warnings
finish
I='exec("def I(u): return [e.get(\"text\",\"\") for e in log(u) if e.get(\"c3\") == \"info\"]", globals())'
check "Claude Code's notices: a low one said as it is" "$I"' or "Claude Code 2.1.333 is available." in I("a1")'
check "and a high one as a warning" "$I"' or "Claude warns: Your settings.json has an invalid permissions rule and it was skipped." in I("a1")'
check "Codex's settings: what, the file and its line, and its advice" "$I"' or "Codex\x27s settings: Unknown key `sandbox_mod` in config (in C:\\Users\\tom\\.codex\\config.toml, line 4). Did you mean `sandbox_mode`?" in I("c1")'
check "the folders its sandbox can't protect" "$I"' or any(x.startswith("Codex\x27s sandbox can\x27t protect folders that anyone on this computer can write to: C:\\proj\\build, C:\\tools, and 2 more.") for x in I("c1"))'
check "its safety checks' warning" "$I"' or "Codex\x27s safety checks warn: This thread asked to read files outside the project." in I("c1")'
