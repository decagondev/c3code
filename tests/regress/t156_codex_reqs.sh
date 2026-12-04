# What an organization allows Codex (roadmap 99): a Codex thread in full-access mode, where the organization's
# requirements allow only asking and the read-only and folder sandboxes. Codex falls back as it starts; c3code says so
# once, in plain words, and never Codex's own words about it. A mode switched in place to what's allowed goes as before;
# to full access again, what isn't allowed isn't sent, it's said what Codex goes on with, and the next message goes.
fresh <<J
{"current":"c1","tabs":["c1"],"threads":[{"uid":"c1","title":"C","folder":"C:\\\\proj","mode":3,"provider":1,"session":"","model":"","has_messages":false,"created":$(now),"updated":$(now)}]}
J
rm -f "$W/proj/fake_codex_reqs.txt" "$W/proj/fake_codex_log.txt"
launch FAKE_CODEX_REQS=1
sleep 3
composer "edit the file"; sleep 6
palette "auto mode"; sleep 2
palette "full access mode"; sleep 2
shot t156_codex_reqs
composer "and now"; sleep 6
finish
I='exec("def Q(): return [l for l in read(W + \"/proj/fake_codex_reqs.txt\").splitlines() if l.strip()]\ndef T(): return [e.get(\"text\",\"\") for e in log(\"c1\")]", globals())'
check "asked what the organization allows, apart from the others' ids" "$I"' or "\"id\":2000000099,\"method\":\"configRequirements/read\"" in read(W + "/proj/fake_codex_log.txt")'
check "said once, in plain words, as it started" "$I"' or sum(1 for x in T() if "don\x27t allow full access or working without asking: Codex works read-only, asking when it needs to." in x and "set by C:\\ProgramData\\OpenAI\\Codex\\requirements.toml" in x) == 1'
check "Codex's own words about it aren't shown" "$I"' or not any("disallowed by requirements" in x or "Managed {" in x for x in T())'
check "a mode that's allowed: as before" "$I"' or any(x.startswith("Codex works in auto mode from your next message") for x in T())'
check "full access again: said what Codex goes on with" "$I"' or any("don\x27t allow full access or working without asking: Codex goes on writing only in its folder, asking when it needs to." in x for x in T())'
check "the next message went: not refused, and nothing it doesn't allow asked for" "$I"' or (len(Q()) == 2 and "and now" in Q()[1] and "\"workspaceWrite\"" in Q()[1] and "dangerFullAccess" not in Q()[1] and "\"never\"" not in Q()[1] and any("Second turn works too." in x for x in T()))'
