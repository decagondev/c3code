# What's in the context, from Claude Code (roadmap 59a): with its session running, "What's in the agent's context?"
# asks Claude Code (get_context_usage, summary) and says its own count: how much is in use of its window, each part,
# the memory files, the MCP tools by server. When it can't say, c3code's estimate, said as one, with why.
fresh <<J
{"current":"a1","tabs":["a1"],"threads":[
 {"uid":"a1","title":"Alpha task","folder":"C:\\\\proj","mode":0,"provider":0,"session":"","model":"","created":$(now),"updated":$(now)}]}
J
rm -f "$W/proj/input_x.txt"
launch FAKE_STEPS=1 FAKE_INPUT_LOG='C:\proj\input_x.txt'
sleep 3
composer "hello"; sleep 5
palette "whats in the agent"; sleep 4
shot t117_context_claude
finish
launch FAKE_STEPS=1 FAKE_CONTEXT_FAIL=1
sleep 3
composer "again"; sleep 5
palette "whats in the agent"; sleep 4
finish
C='exec("def C(): return [e[\"text\"] for e in log(\"a1\") if e.get(\"c3\") == \"context\"]", globals())'
check "asked Claude Code: get_context_usage, the summary" '"\"subtype\":\"get_context_usage\",\"detail\":\"summary\"" in read(W + "/proj/input_x.txt")'
check "its own count: in use, of its window, on its model" "$C"' or (C() and C()[0].startswith("**Claude Code\x27s own count: 33k of 1M tokens in use** (3%), on claude-opus-5-5."))'
check "each part, what loads only when used, what's kept free and the room left" "$C"' or (C() and all(s in C()[0] for s in ("- System prompt: 4.0k tokens", "- Messages: 5.1k tokens", "### Loaded only when it\x27s used", "- Autocompact buffer: 33k tokens (room for compacting)", "- Free space: 925k tokens")))'
check "its memory files, and its MCP tools by server" "$C"' or (C() and "CLAUDE.md`: 412 tokens" in C()[0] and "- github: 9.4k tokens" in C()[0])'
check "when it can't say: c3code's estimate, said as one, with why" "$C"' or (len(C()) == 2 and C()[1].startswith("Claude Code couldn\x27t say (Context usage is unavailable before the first message), so this is c3code\x27s estimate."))'
