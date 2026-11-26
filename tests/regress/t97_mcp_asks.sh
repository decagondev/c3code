# When an MCP server asks you (roadmap 38a): Claude Code passes the question on; the desktop shows it as a form (a choice,
# a number with its range, yes or no; what's required) or a link (shown, never opened), with the keyboard: Tab, Enter
# sends, Esc cancels. A wrong value is said (to a screen reader too) and not sent; a question withdrawn goes.
fresh <<J
{"current":"a1","tabs":["a1"],"threads":[{"uid":"a1","title":"A","folder":"C:\\\\proj","mode":1,"provider":0,"session":"","model":"","has_messages":false,"created":$(now),"updated":$(now)}]}
J
rm -f "$W/proj/acc_mcp.json"
launch FAKE_ELICIT=form FAKE_STEPS=1
composer "deploy it"; sleep 4
key Down; sleep 0.3                    # Environment: Production
key Tab; sleep 0.3; typ "70000"; key Return; sleep 1   # Port: out of its range
(cd "$W/proj" && wine 'C:\c3\acc_probe.exe' 'C:\proj\acc_mcp.json' </dev/null >/dev/null 2>&1)
shot t97_mcp_asks
key shift+Tab; sleep 0.3; key Tab; sleep 0.3; typ "443"
key Tab; sleep 0.3; key space; sleep 0.3   # Tell the team: yes
key Return; sleep 4
finish
launch FAKE_ELICIT=url FAKE_STEPS=1
composer "sign in"; sleep 4
key Return; sleep 4                     # I've done it
composer "and again"; sleep 4
key Escape; sleep 4                     # Cancel
finish
launch FAKE_ELICIT=form FAKE_ELICIT_WITHDRAW=2500 FAKE_STEPS=1
composer "one more"
for i in $(seq 1 60); do grep -q "The MCP server got: nothing" "$APP/threads/a1.jsonl" 2>/dev/null && break; sleep 0.5; done; sleep 1   # (withdrawn, then the agent goes on: wait for it, not a fixed time)
finish
said() { echo "any(\"$1\" in json.dumps(e, ensure_ascii=False) for e in log(\"a1\"))"; }
check "the question said in the thread, from which MCP server" "$(said 'An MCP server asks you (deploy): Where should it deploy?')"
check "a value out of its range: said (to a screen reader too), not sent" '(lambda a: a["announcer"]["name"] == "Port must be from 1 to 65535.")(json.loads(read(W + "/proj/acc_mcp.json")))'
check "the form sent: the choice's value, the number as a number, yes" "$(said 'The MCP server got: accept env=prod port=443 notify=true.') and $(said 'Sent the answer to the MCP server.')"
check "a link: shown, and I've done it accepts" "$(said 'An MCP server asks you (github): Sign in to GitHub to go on.') and $(said 'The MCP server got: accept env=- port=- notify=-.')"
check "Esc cancels" "$(said 'The MCP server got: cancel') and $(said 'Dismissed the MCP server')"
check "a question withdrawn: gone, said" "$(said 'The MCP server no longer needs an answer.') and $(said 'The MCP server got: nothing')"
