# Claude Code moved to another folder (roadmap 97): "/cd <folder>" in the message box of a Claude Code thread asks the
# session to move (set_cwd, its own /cd) and never sends it as a message; a thread whose session isn't running starts it
# first. A move is said and is the thread's folder from then (saved, and the next session starts there); the same folder
# is said so; one that isn't there, or asked while it works, is said with Claude Code's why. A folder it hasn't been
# trusted in is asked about, naming exactly the folder it named: no, and nothing moves; yes, and it moves. Ctrl+K has it.
fresh <<J
{"current":"a1","tabs":["a1"],"threads":[
 {"uid":"a1","title":"Alpha task","folder":"C:\\\\proj","mode":0,"provider":0,"session":"","model":"","created":$(now),"updated":$(now)}]}
J
rm -rf "$W/proj2" "$W/proj-untrusted"; mkdir -p "$W/proj2" "$W/proj-untrusted"
rm -f "$W/proj/fake_claude_cd.txt"
launch
sleep 3
composer '/cd C:\proj2'; sleep 2.5
composer '/cd C:\proj2'; sleep 2
composer '/cd C:\nowhere'; sleep 2
composer "think hard"; sleep 1.5
composer '/cd C:\proj'; sleep 12   # (past the turn's end: a palette open as it ends puts up its notification, which Wine lets take the keys)
palette "move this thread"; sleep 0.5
typ 'C:\proj-untrusted'; key Return; sleep 2.5
shot t154_claude_cd_trust
key n; sleep 1.5
palette "move this thread"; sleep 0.5
typ 'C:\proj-untrusted'; key Return; sleep 2.5
key y; sleep 2.5
finish
launch
sleep 3
composer '/cd C:\proj-untrusted'; sleep 2.5
finish
I='exec("def I(): return [e.get(\"text\",\"\") for e in log(\"a1\") if e.get(\"c3\") in (\"info\", \"error\")]\ndef F(): return read(W + \"/proj/fake_claude_cd.txt\") + read(W + \"/proj2/fake_claude_cd.txt\") + read(W + \"/proj-untrusted/fake_claude_cd.txt\")", globals())'
check "its session started; asked with set_cwd; the move said" "$I"' or ("\"subtype\":\"set_cwd\",\"path\":\"C:\\\\proj2\"" in F() and "Claude Code moved to C:\\proj2." in I())'
check "the same folder: said so" "$I"' or "Claude Code is in C:\\proj2 already." in I()'
check "one that isn't there: Claude Code's why" "$I"' or "Claude Code didn\x27t move: Couldn\x27t find a directory at C:\\nowhere." in I()'
check "while it works: Claude Code's why, and it stayed" "$I"' or any(x.startswith("Claude Code didn\x27t move: A turn is in progress") for x in I()) and "Claude Code moved to C:\\proj." not in I()'
check "not trusted: asked; no, and nothing moved" "$I"' or ("Claude Code didn\x27t move: the folder wasn\x27t trusted." in I() and F().count("\"trust_accepted\":true") == 1)'
check "yes: asked again with that trust, exactly; it moved" "$I"' or ("\"trust_accepted\":true,\"trusted_directory\":\"C:\\\\proj-untrusted\"" in F() and "Claude Code moved to C:\\proj-untrusted." in I())'
check "the thread's folder from then, saved; the next session started there" "$I"' or (next(t for t in j["threads"] if t["uid"] == "a1")["folder"] == "C:\\proj-untrusted" and "Claude Code is in C:\\proj-untrusted already." in I())'
check "never sent as a message" 'not any(e.get("c3") not in ("info", "error") and "/cd" in json.dumps(e) for e in log("a1"))'
