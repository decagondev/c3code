# A rule Claude Code keeps, forgotten (roadmap 83a): "Forget a rule Claude Code keeps..." lists the rules it keeps in a
# settings file (what each does, where it's kept; those for this session only listed, not offered); one chosen is
# taken out of that file, the rest of it as it was, the rules are asked again, and the thread says it's gone. One
# whose file isn't there: said, with why.
fresh <<J
{"current":"a1","tabs":["a1"],"threads":[
 {"uid":"a1","title":"Alpha task","folder":"C:\\\\proj","mode":0,"provider":0,"session":"","model":"","created":$(now),"updated":$(now)}]}
J
rm -rf "$W/proj/.claude" "$W"/proj/menu*.txt
mkdir -p "$W/proj/.claude"
printf '{\n  "permissions": {\n    "allow": [\n      "Bash(make:*)",\n      "Bash(ls:*)"\n    ],\n    "ask": ["Bash(git push:*)"]\n  }\n}\n' > "$W/proj/.claude/settings.local.json"
launch FAKE_STEPS=1 C3_TEST_MENU_DUMP='C:\proj\menu.txt'
sleep 3
composer "hello"; sleep 5
palette "forget a rule"; sleep 3
cp "$W/proj/menu.txt" "$W/proj/menu1.txt"
shot t141_rule_forget
key Down; sleep 0.5; key Return; sleep 5              # Bash(make:*): out of the local settings file
palette "forget a rule"; sleep 3
cp "$W/proj/menu.txt" "$W/proj/menu2.txt"
key Down; sleep 0.5; key Down; sleep 0.5; key Down; sleep 0.5; key Return; sleep 3   # Bash(npm run test:*): the project's settings file isn't there
finish
cp "$W/proj/.claude/settings.local.json" "$W/proj/after.json"
rm -rf "$W/proj/.claude"
I='exec("def I(): return [e.get(\"text\",\"\") for e in log(\"a1\") if e.get(\"c3\") in (\"info\", \"error\")]", globals())'
check "listed: the rules kept in a file, what each does, where; the session's, not offered" '[l.split("\t") for l in read(W + "/proj/menu1.txt").splitlines()] == [["Allowed: Bash(make:*)", "the project\x27s local settings"], ["Allowed: Bash(ls:*)", "the project\x27s local settings"], ["Asks first: Bash(git push:*)", "the project\x27s local settings"], ["Allowed: Bash(npm run test:*)", "the project\x27s settings"], ["Never allowed: Read(./.env)", "your settings"], [""], ["1 for this session only: they end with it"]]'
check "one chosen: out of its file, the rest of it as it was" 'read(W + "/proj/after.json") == "{\n  \"permissions\": {\n    \"allow\": [\n      \"Bash(ls:*)\"\n    ],\n    \"ask\": [\"Bash(git push:*)\"]\n  }\n}\n"'
check "asked again: gone, said" "$I"' or "Claude Code no longer has the rule `Bash(make:*)` (allowed without asking): it\x27s out of the project\x27s local settings (`C:\\proj\\.claude\\settings.local.json`)." in I()'
check "and not listed again" '"Allowed: Bash(make:*)" not in read(W + "/proj/menu2.txt") and "Allowed: Bash(ls:*)" in read(W + "/proj/menu2.txt")'
check "one whose file isn't there: said, with why" "$I"' or "c3code couldn\x27t forget the rule `Bash(npm run test:*)`: the file isn\x27t there, or can\x27t be read (`C:\\proj\\.claude\\settings.json`)." in I()'
