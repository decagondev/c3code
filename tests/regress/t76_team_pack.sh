# A team pack (features/packs.c, work/pack_core): added from a git repository after seeing what it brings; its recipes,
# plugin, routing and MCP servers in use; its rules taken into a project; then a newer version published, picked up by
# Update team packs and applied again (the project's rules too).
PK=$(mktemp -d); mkdir -p "$PK/pack/plugins/hello" "$W/packproj"; rm -f "$W/packproj/AGENTS.md" "$W/packproj/CLAUDE.md"
(cd "$PK/pack" && git init -q -b main && git config user.email t@t && git config user.name T \
  && printf '{"name":"Acme","version":"1.0.0","description":"How Acme works"}' > pack.json \
  && printf -- '- Write tests first.\n' > AGENTS.md && printf '## Ship it\nCommit, push, open a pull request.\n' > recipes.md \
  && printf '{"name":"Hello","commands":[{"title":"Say hello from the pack","run":"echo hi"}]}' > plugins/hello/plugin.json \
  && printf '{"claude":{"quick":"pack-quick-model"}}' > routing.json && printf '{"mcpServers":{"wiki":{"command":"wiki-mcp"}}}' > mcp.json \
  && git add -A && git commit -qm v1)
fresh <<J
{"current":"t1","tabs":["t1"],"threads":[{"uid":"t1","title":"T","folder":"C:\\\\packproj","mode":0,"provider":0,"session":"","model":"","has_messages":true,"created":$(now),"updated":$(now)}]}
J
launch
sleep 3; palette "add a team pack"; sleep 1.5
typ "Z:$PK/pack"; key Return; sleep 6
shot t76_ask
key Return; sleep 3          # Yes: add it
palette "use the team's rules in this project"; sleep 3
(cd "$PK/pack" && printf '{"name":"Acme","version":"1.1.0"}' > pack.json && printf -- '- Write tests first.\n- Small commits.\n' > AGENTS.md && git commit -qam v1.1)
palette "update team packs"; sleep 10
shot t76_updated
finish
check "added: kept from its repository, at its version, updated since (1.1.0)" '[ (p["name"], p["version"]) for p in j["settings"].get("packs", []) ] == [("Acme", "1.1.0")] and os.path.exists(j["settings"]["packs"][0]["dir"].replace("C:\\", W + "/").replace("\\", "/") + "/pack.json")'
check "its recipes are in yours (its own part)" '"<!-- c3code team pack: Acme" in read(APP + "/recipes.md") and "## Ship it" in read(APP + "/recipes.md")'
check "its routing fills an agent you hadn't set" 'j["settings"].get("routing", {}).get("0", {}).get("quick") == "pack-quick-model"'
check "its rules in the project, from the new version; CLAUDE.md imports them" '"- Small commits." in read(W + "/packproj/AGENTS.md") and "(1.1.0)" in read(W + "/packproj/AGENTS.md") and "@AGENTS.md" in read(W + "/packproj/CLAUDE.md")'
check "the project it went into is remembered, for the updates" 'len(j["settings"]["packs"][0].get("rules", [])) == 1'
rm -rf "$PK" "$W/packproj"
