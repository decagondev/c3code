# When an MCP server asks, under Codex (roadmap 79a): Codex asks before it runs an MCP tool (an approval: allow; allow
# for this thread, so it isn't asked again; decline), and a server's own question is the same form as Claude Code's
# (38a). Before, c3code refused both, so the tool never ran.
fresh <<J
{"current":"c1","tabs":["c1"],"threads":[{"uid":"c1","title":"C","folder":"C:\\\\proj","mode":1,"provider":1,"session":"","model":"","has_messages":false,"created":$(now),"updated":$(now)}]}
J
rm -f "$W/proj/fake_codex_log.txt"
launch FAKE_STEPS=1
composer "deploy it"; sleep 4
shot t137_codex_mcp_approval
key alt+y; sleep 3                       # Allow for this thread
key Down; sleep 0.3; key Return; sleep 4 # Environment: prod, sent
composer "deploy it again"; sleep 4
key alt+a; sleep 3                       # Allow (once)
key Escape; sleep 3                      # the server's question: dismissed
key alt+d; sleep 4                       # asked again (not kept): declined
finish
L="$W/proj/fake_codex_log.txt"
ans() { echo "[l for l in read(\"$L\").splitlines() if '\"id\":\"$1\"' in l and '\"result\"' in l]"; }
said() { echo "any(\"$1\" in json.dumps(e, ensure_ascii=False) for e in log(\"c1\"))"; }
check "the tool's run: an approval, with its arguments" "$(said 'Waiting for approval to run: asker' ) and $(said 'tool deploy: target web-1')"
check "allowed for this thread: accept, persist session; not asked again" "(lambda a: len(a) == 2 and '\"action\":\"accept\"' in a[0] and '\"persist\":\"session\"' in a[0] and 'persist' not in a[1])($(ans mcp-1)) and $(said "Codex won't ask again for this tool in this thread")"
check "the server's question: the form, its choice sent" "$(said 'An MCP server asks you (asker): Which environment?') and (lambda a: len(a) == 2 and '\"content\":{\"env\":\"prod\"}' in a[0] and '\"action\":\"cancel\"' in a[1])($(ans mcp-2))"
check "the first turn's tool ran twice, asked once" "$(said 'Deployed both.') and len($(ans mcp-3)) == 1"
check "asked again after a one-time allow, and declined" "'\"action\":\"decline\"' in $(ans mcp-3)[0]"
