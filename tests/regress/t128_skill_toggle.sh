# A Codex skill turned off or on (roadmap 70a): "Turn a Codex skill off or on..." lists the thread's Codex skills, a
# check by the ones that are on; one chosen goes the other way (skills/config/write, by its path), what took effect is
# said, and the list is asked again: a skill that's off isn't offered in the "/" menu, and is listed to turn on again.
fresh <<J
{"current":"c1","tabs":["c1"],"threads":[
 {"uid":"c1","title":"Codex task","folder":"C:\\\\proj","mode":1,"provider":1,"session":"","model":"","created":$(now),"updated":$(now)}]}
J
rm -f "$W/proj/fake_codex_log.txt" "$W"/proj/menu*.txt
launch FAKE_CODEX_SKILLS=1 C3_TEST_MENU_DUMP='C:\proj\menu.txt'
sleep 3
composer "edit the file"; sleep 5
palette "turn a codex skill"; sleep 2
cp "$W/proj/menu.txt" "$W/proj/menu1.txt"
shot t128_skill_toggle
key Down; sleep 0.5; key Return; sleep 3       # pdf-reader: off
palette "turn a codex skill"; sleep 2
cp "$W/proj/menu.txt" "$W/proj/menu2.txt"
key Down; sleep 0.5; key Down; sleep 0.5; key Return; sleep 3   # old-skill: on
finish
launch FAKE_CODEX_SKILLS=1 FAKE_SKILL_WRITE_FAIL=1 C3_TEST_MENU_DUMP='C:\proj\menu.txt'
sleep 3
composer "edit the file again"; sleep 5
palette "turn a codex skill"; sleep 2
key Down; sleep 0.5; key Return; sleep 3
finish
I='exec("def I(): return [e.get(\"text\",\"\") for e in log(\"c1\") if e.get(\"c3\") in (\"info\", \"error\")]", globals())'
check "listed: its skills, a check by the ones that are on" '[l.split("\t")[0] for l in read(W + "/proj/menu1.txt").splitlines()] == ["*pdf-reader", "old-skill"]'
check "one chosen: skills/config/write, by its path, the other way" 'any("skills/config/write" in l and "pdf-reader" in l and "SKILL.md" in l and "\"enabled\":false" in l for l in read(W + "/proj/fake_codex_log.txt").splitlines())'
check "what took effect, said; the list asked again, shown as off" "$I"' or ("Codex turned the skill pdf-reader off: it isn\x27t offered until you turn it on again." in I() and [l.split("\t")[0] for l in read(W + "/proj/menu2.txt").splitlines()] == ["pdf-reader", "old-skill"])'
check "and on again" "$I"' or "Codex turned the skill old-skill on." in I()'
check "refused: said, with why" "$I"' or any(x.startswith("Codex couldn\x27t turn the skill pdf-reader off or on (config.toml is read-only)") for x in I())'
