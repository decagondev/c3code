# A project's MCP servers for Codex, whole (roadmap 78): they go in its thread's config (thread/start, over stdin),
# with each server's env and a URL's headers; none of them is on Codex's command line any more.
M="$W/mcx"; rm -rf "$M"; mkdir -p "$M"; : > "$M/no_git_here"
printf '{"mcpServers":{"docs":{"command":"docs-mcp","args":["--stdio"],"env":{"DOCS_KEY":"k-secret-1"}},"web":{"type":"http","url":"https://mcp.example.com/mcp","headers":{"Authorization":"Bearer t-secret-2"}}}}\n' > "$M/.mcp.json"
fresh <<J
{"current":"c1","tabs":["c1"],"threads":[
 {"uid":"c1","title":"Codex task","folder":"C:\\\\mcx","mode":1,"provider":1,"session":"","model":"","created":$(now),"updated":$(now)}]}
J
launch
sleep 3
composer "edit the file"; sleep 5
finish
check "in its thread's config, whole: env, and a URL's headers" 'any("thread/start" in l and "\"config\":{\"mcp_servers\":{\"docs\":{\"command\":\"docs-mcp\",\"args\":[\"--stdio\"],\"env\":{\"DOCS_KEY\":\"k-secret-1\"}},\"web\":{\"url\":\"https://mcp.example.com/mcp\",\"http_headers\":{\"Authorization\":\"Bearer t-secret-2\"}}}}" in l for l in read("'"$M"'/fake_codex_log.txt").splitlines())'
check "none of them on its command line" 'read("'"$M"'/fake_codex_args.txt") and not any(x in read("'"$M"'/fake_codex_args.txt") for x in ("mcp_servers", "docs-mcp", "secret"))'
