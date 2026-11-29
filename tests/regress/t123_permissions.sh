# What the agent may do here (roadmap 65a): "What may the agent do here?" in the command palette asks the agent (Claude
# Code's list_permission_rules, Codex's config/read for the folder) and says the answer in the thread: Claude Code's rules
# by allow, ask and deny, with where each is set, the extra folders and a settings file it skipped; for Codex, the
# thread's own mode first, then what its settings say, and where.
fresh <<J
{"current":"a1","tabs":["a1","c1"],"threads":[
 {"uid":"a1","title":"Alpha task","folder":"C:\\\\proj","mode":0,"provider":0,"session":"","model":"","created":$(now),"updated":$(now)},
 {"uid":"c1","title":"Codex task","folder":"C:\\\\proj","mode":1,"provider":1,"session":"","model":"","created":$(now),"updated":$(now)}]}
J
rm -f "$W/proj/input_p.txt" "$W/proj/fake_codex_log.txt"
launch FAKE_STEPS=1 FAKE_INPUT_LOG='C:\proj\input_p.txt'
sleep 3
composer "hello"; sleep 5
palette "What may the agent do here"; sleep 3
shot t123_permissions_claude
key ctrl+Tab; sleep 2
composer "edit the file"; sleep 5
palette "What may the agent do here"; sleep 3
shot t123_permissions_codex
finish
P='exec("def P(u): return [e[\"text\"] for e in log(u) if e.get(\"c3\") == \"permissions\"]", globals())'
check "Claude Code asked: list_permission_rules" '"\"subtype\":\"list_permission_rules\"" in read(W + "/proj/input_p.txt")'
check "its rules: allowed, with its reading and where it's set; never allowed" "$P"' or (P("a1") and P("a1")[0].startswith("**Claude Code has 2 rules here.**") and "### Allowed without asking\n\n- `Bash(npm run test:*)`: Any Bash command starting with **npm run test** \u00b7 the project\x27s settings" in P("a1")[0] and "### Never allowed\n\n- `Read(./.env)` \u00b7 your settings" in P("a1")[0])'
check "the extra folder, and the settings file it skipped" "$P"' or (P("a1") and "- `C:\\shared` \u00b7 the project\x27s local settings" in P("a1")[0] and "settings.local.json`: Invalid JSON" in P("a1")[0])'
check "Codex: config/read for the folder" '"config/read" in read(W + "/proj/fake_codex_log.txt") and "\"cwd\":\"C:\\\\proj\"" in read(W + "/proj/fake_codex_log.txt")'
check "the thread's own mode first, then what its settings say, and where" "$P"' or (P("c1") and P("c1")[0].startswith("**This thread:** it asks when it needs more than its sandbox allows; its sandbox: writes in the project only.") and "- Asking: asks before running anything it doesn\x27t know to be safe \u00b7 set in your config" in P("c1")[0] and "- Sandbox: writes in the project only \u00b7 set in the project\x27s `C:\\proj\\.codex`" in P("c1")[0] and "`C:\\out`" in P("c1")[0])'
