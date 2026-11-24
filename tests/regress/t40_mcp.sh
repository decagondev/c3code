# MCP servers per project: .mcp.json goes to Claude (--mcp-config) and to an ACP agent's session.
printf '{"mcpServers": {"fs": {"command": "npx", "args": ["-y", "server-fs"], "env": {"ROOT": "C:/proj"}}}}\n' > "$W/proj/.mcp.json"
rm -f "$W/proj/fake_claude_args.txt" "$W/proj/fake_acp_log.txt"
fresh <<J
{"current":"c1","tabs":["c1","g1"],"threads":[
 {"uid":"c1","title":"C","folder":"C:\\\\proj","mode":0,"provider":0,"session":"","model":"","has_messages":true,"created":$(now),"updated":$(now)},
 {"uid":"g1","title":"G","folder":"C:\\\\proj","mode":0,"provider":2,"session":"","model":"","has_messages":true,"created":$(now),"updated":$(now)}]}
J
launch
sleep 3; composer "hello claude"; sleep 6
key ctrl+Tab; sleep 1.5; composer "hello grok"; sleep 8
finish
rm -f "$W/proj/.mcp.json"
check "Claude got --mcp-config with the project's file" '"--mcp-config" in read(W + "/proj/fake_claude_args.txt") and ".mcp.json" in read(W + "/proj/fake_claude_args.txt")'
check "Grok's session lists the server" 'any("session/new" in l and "\"name\":\"fs\"" in l and "\"command\":\"npx\"" in l for l in read(W + "/proj/fake_acp_log.txt").splitlines())'
