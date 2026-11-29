# Codex's sandbox on Windows (roadmap 64a): as a Codex thread's session opens, c3code asks windowsSandbox/readiness;
# if it isn't set up, the thread says so once, with what it's for and how to set it up; "Set up Codex's sandbox as an
# administrator" (or "as you") in the palette sends windowsSandbox/setupStart and says how it went; the agent doctor
# says it too. Set up already: nothing said.
fresh <<J
{"current":"c1","tabs":["c1","c2"],"threads":[
 {"uid":"c1","title":"Codex task","folder":"C:\\\\proj","mode":1,"provider":1,"session":"","model":"","created":$(now),"updated":$(now)},
 {"uid":"c2","title":"Codex ready","folder":"C:\\\\proj","mode":1,"provider":1,"session":"","model":"","created":$(now),"updated":$(now)}]}
J
rm -f "$W/proj/fake_codex_log.txt" "$APP/doctor.md"
launch FAKE_SANDBOX=notConfigured
sleep 3
composer "edit the file"; sleep 6
palette "sandbox as an administrator"; sleep 4
shot t122_codex_sandbox
palette "agent doctor"
for i in $(seq 1 200); do [ -f "$APP/doctor.md" ] && break; sleep 1; done; echo "  (doctor took about ${i}s)"
sleep 1
key Escape; sleep 1
finish
cp "$W/proj/fake_codex_log.txt" "$W/proj/fake_codex_log1.txt" 2>/dev/null
launch FAKE_SANDBOX=updateRequired FAKE_SANDBOX_SETUP_FAIL=1
sleep 3
composer "edit the file again"; sleep 6
palette "sandbox as you"; sleep 4
finish
launch
sleep 3
key ctrl+Tab; sleep 2
composer "hello"; sleep 6
finish
S='exec("def S(u): return [e[\"text\"] for e in log(u) if \"sandbox\" in e.get(\"text\",\"\") and e.get(\"c3\") in (\"info\", \"error\")]", globals())'
check "asked as its session opened: windowsSandbox/readiness" '"windowsSandbox/readiness" in read(W + "/proj/fake_codex_log1.txt")'
check "not set up: said once, with what it's for and how to set it up" "$S"' or (len([s for s in S("c1") if s.startswith("Codex says its sandbox isn\x27t set up on this computer.")]) == 1 and "keeps the commands Codex runs to the folders and network its mode allows" in S("c1")[0] and "Set up Codex\x27s sandbox" in S("c1")[0])'
check "set up as an administrator: windowsSandbox/setupStart, elevated, in its folder" '"windowsSandbox/setupStart" in read(W + "/proj/fake_codex_log1.txt") and "\"mode\":\"elevated\"" in read(W + "/proj/fake_codex_log1.txt")'
check "and said: Windows asks first, then it's set up" "$S"' or ("Setting up Codex\x27s sandbox as an administrator: Windows asks you first." in S("c1") and "Codex\x27s sandbox is set up." in S("c1"))'
check "the agent doctor: its sandbox on Windows" '"- Its sandbox on Windows: " in read(APP + "/doctor.md")'
check "after an update: said; set up as you, which failed: said, with why" "$S"' or (any(s.startswith("Codex says its sandbox needs setting up again (after an update).") for s in S("c1")) and "Codex couldn\x27t set up its sandbox: The administrator\x27s prompt was declined" in S("c1") and "\"mode\":\"unelevated\"" in read(W + "/proj/fake_codex_log.txt"))'
check "set up already: nothing said" "$S"' or not S("c2")'
