# MCP servers fixed from c3code (roadmap 54a): where the thread says one needs signing in or didn't start, it says how
# to fix it here; "Sign in to the MCP server github" (mcp_authenticate) opens its page and asks Claude Code until it's
# connected, then says so; "Start the MCP server db again" (mcp_reconnect) says it's starting, then connected; "Turn
# the MCP server github off for this session" (mcp_toggle) says so; and then nothing needs you for them.
fresh <<J
{"current":"a1","tabs":["a1"],"threads":[
 {"uid":"a1","title":"Alpha task","folder":"C:\\\\proj","mode":0,"provider":0,"session":"","model":"","created":$(now),"updated":$(now)}]}
J
rm -f "$APP/mcp_opened.txt" "$W"/proj/acc_m*.json
probe() { (cd "$W/proj" && wine 'C:\c3\acc_probe.exe' "$@" </dev/null >/dev/null 2>&1); sleep 0.3; }
launch C3CODE_NO_OPEN=1 FAKE_MCP=1 FAKE_STEPS=1
sleep 3
composer "hello"; sleep 5
palette "Sign in to the MCP server github"; sleep 9
cp "$APP/mcp_opened.txt" "$W/proj/mcp_opened1.txt" 2>/dev/null
palette "Start the MCP server db again"; sleep 6
key ctrl+shift+a; sleep 1.5
probe 'C:\proj\acc_m1.json'
key Escape; sleep 0.5
shot t114_mcp_fix
finish
launch C3CODE_NO_OPEN=1 FAKE_MCP=1 FAKE_STEPS=1
sleep 3
composer "again"; sleep 5
palette "Turn the MCP server github off"; sleep 4
finish
A='exec("def A(n): return json.loads(read(W + \"/proj/acc_m\" + str(n) + \".json\"))", globals())'
check "where it says one needs signing in, it says how to fix it here" 'any(e.get("c3") == "info" and e.get("text","") == "Fix it here: Ctrl+K, then Sign in to the MCP server github." for e in log("a1"))'
check "signing in: its page opened, then it's connected, said" '"github.com/login/oauth/authorize" in read(W + "/proj/mcp_opened1.txt") and any(e.get("c3") == "info" and e.get("text","") == "The MCP server github is connected now: Claude Code can use its tools." for e in log("a1"))'
check "started again: said it's starting, then connected" 'any(e.get("text","") == "The MCP server db is starting again." for e in log("a1")) and any(e.get("text","") == "The MCP server db is connected now: Claude Code can use its tools." for e in log("a1"))'
check "then nothing needs you for them" "$A"' or "MCP server" not in json.dumps(A(1)["C3Inbox/list"])'
check "turned off for this session: said" 'any(e.get("c3") == "info" and e.get("text","").startswith("The MCP server github is off for this session") for e in log("a1"))'
