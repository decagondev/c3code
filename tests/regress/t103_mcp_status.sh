# MCP servers that didn't start (roadmap 45a): one that needs signing in and one that failed, each said once in the
# thread with what fixes it (not the one that started), and the thread in everything that needs you.
fresh <<J
{"current":"a1","tabs":["a1"],"threads":[
 {"uid":"a1","title":"Alpha task","folder":"C:\\\\proj","mode":0,"provider":0,"session":"","model":"","created":$(now),"updated":$(now)}]}
J
rm -f "$W"/proj/acc_m*.json
probe() { (cd "$W/proj" && wine 'C:\c3\acc_probe.exe' "$@" </dev/null >/dev/null 2>&1); sleep 0.3; }
launch FAKE_MCP=1 FAKE_STEPS=1
sleep 3
composer "look at the issues"; sleep 6
composer "and again"; sleep 6
key ctrl+shift+a; sleep 1.5
probe 'C:\proj\acc_m1.json'
shot t103_mcp_status
key Escape; sleep 0.5
finish
A='exec("def A(n): return json.loads(read(W + \"/proj/acc_m\" + str(n) + \".json\"))", globals())'
check "one that needs signing in: said, with what fixes it" 'any(e.get("c3") == "error" and e.get("text","") == "The MCP server github needs signing in, so Claude can\x27t use its tools: run claude mcp login github, then send your next message." for e in log("a1"))'
check "one that didn't start: said, with its error" 'any(e.get("c3") == "error" and e.get("text","") == "The MCP server db didn\x27t start, so Claude can\x27t use its tools: spawn psql-mcp ENOENT." for e in log("a1"))'
check "each once, and not the one that started" 'sum(1 for e in log("a1") if "The MCP server" in e.get("text","")) == 2 and not any("docs" in e.get("text","") and "MCP server" in e.get("text","") for e in log("a1"))'
check "and in everything that needs you" "$A"' or "an MCP server didn\x27t start" in json.dumps(A(1)["C3Inbox/list"])'
