# Codex takes on Claude Code's setup (roadmap 69a): "Set Codex up like Claude Code..." asks a Codex session what it
# finds (externalAgentConfig/detect: this project and your home), lists it with what each is and where, all chosen but
# past conversations; Enter brings the chosen ones over (externalAgentConfig/import), and how it went is said, kind by
# kind, with why what couldn't come over didn't.
fresh <<J
{"current":"c1","tabs":["c1"],"threads":[
 {"uid":"c1","title":"Codex task","folder":"C:\\\\proj","mode":1,"provider":1,"session":"","model":"","created":$(now),"updated":$(now)}]}
J
rm -f "$W/proj/fake_codex_log.txt" "$W"/proj/acc_e*.json
probe() { (cd "$W/proj" && wine 'C:\c3\acc_probe.exe' "$@" </dev/null >/dev/null 2>&1); sleep 0.3; }
launch
sleep 3
composer "edit the file"; sleep 5
palette "set codex up like claude"; sleep 3
probe 'C:\proj\acc_e1.json'
shot t127_codex_takes_setup
key Return; sleep 4
finish
E='exec("def L(): return json.loads(read(W + \"/proj/acc_e1.json\")).get(\"C3ExtImport/list\", {}).get(\"items\", [])\ndef I(): return [e.get(\"text\",\"\") for e in log(\"c1\") if e.get(\"c3\") == \"info\"]", globals())'
check "asked: what Codex finds, here and in your home" '"externalAgentConfig/detect" in read(W + "/proj/fake_codex_log.txt") and "\"includeHome\":true" in read(W + "/proj/fake_codex_log.txt")'
check "listed: what each is and where" "$E"' or [i["name"] for i in L()] == ["CLAUDE.md, as AGENTS.md: Import CLAUDE.md into AGENTS.md \u00b7 C:\\proj", "Skills (lint, deploy): Copy skills from Claude Code \u00b7 your home", "MCP servers (github): Add Claude Code\x27s MCP servers \u00b7 C:\\proj", "Past conversations (1): Recent Claude Code conversations \u00b7 C:\\proj"]'
check "all chosen but past conversations" "$E"' or [bool(i["state"] & 2) for i in L()] == [True, True, True, False]'
check "Enter: the chosen ones brought over, not past conversations" '[("\"itemType\":\"SKILLS\"" in l, "\"itemType\":\"SESSIONS\"" in l) for l in read(W + "/proj/fake_codex_log.txt").splitlines() if l.startswith("<<") and "\"externalAgentConfig/import\"" in l] == [(True, False)]'
check "how it went, kind by kind, and why what didn't come over" "$E"' or "Codex brought Claude Code\x27s setup over: CLAUDE.md, as AGENTS.md (1), Skills (2). It couldn\x27t bring over: MCP servers: github needs a token Codex doesn\x27t have." in I()'
