# Agents that are signed out, and agents installed with npm (roadmap 51, a fix from the owner's report): Claude Code
# installed with npm (its native claude.exe in npm's package, no claude.exe on PATH) found by the doctor, which runs its
# sign-in check; the doctor asks Codex whether it is signed in; a turn that fails because the agent is signed out says
# so, with how to sign in.
NPM="$APP/../npm/node_modules/@anthropic-ai/claude-code/bin"
mv "$BIN/claude.exe" "$BIN/claude.exe.hidden"
mkdir -p "$NPM"; cp "$BIN/claude.exe.hidden" "$NPM/claude.exe"
fresh <<J
{"current":"t1","tabs":["t1","c1"],"threads":[
 {"uid":"t1","title":"Claude task","folder":"C:\\\\proj","mode":0,"provider":0,"session":"","model":"","created":$(now),"updated":$(now)},
 {"uid":"c1","title":"Codex task","folder":"C:\\\\proj","mode":2,"provider":1,"session":"","model":"","created":$(now),"updated":$(now)}]}
J
rm -f "$APP/doctor.md"
launch FAKE_CODEX_SIGNED_OUT=1 FAKE_SIGNED_OUT=1 FAKE_AUTH_JSON='{"loggedIn":true,"authMethod":"claude.ai","apiProvider":"firstParty"}'
palette "agent doctor"
for i in $(seq 1 200); do [ -f "$APP/doctor.md" ] && break; sleep 1; done; echo "  (doctor took about ${i}s)"
sleep 1
key Escape; sleep 1
composer "what is the project about?"; sleep 5
shot t109_claude_signed_out
key ctrl+Tab; sleep 2
composer "read what the project is about"; sleep 6
shot t109_codex_signed_out
finish
mv "$BIN/claude.exe.hidden" "$BIN/claude.exe"; rm -rf "$APP/../npm"
check "Claude Code installed with npm: found, at npm's own claude.exe, with its version" '"npm\\node_modules\\@anthropic-ai\\claude-code\\bin\\claude.exe`" in read(APP + "/doctor.md") and read(APP + "/doctor.md").count("fake-") == 9'
check "and its sign-in checked (claude auth status ran)" '"- Claude Code\x27s sign-in: signed in" in read(APP + "/doctor.md")'
check "Codex: the app-server answers, but it is signed out, with how to sign in" '"the app-server answers" in read(APP + "/doctor.md") and "Sign-in: **signed out, or its sign-in couldn\x27t be renewed** (Your access token could not be refreshed" in read(APP + "/doctor.md") and "`codex login`" in read(APP + "/doctor.md")'
check "a Claude turn signed out: said, with how to sign in" 'any(e.get("c3") == "error" and e.get("text","").startswith("Claude Code is signed out (its sign-in ended and couldn\x27t be renewed), so it didn\x27t answer. Sign in again: claude auth login") for e in log("t1"))'
check "a Codex turn signed out: said, with how to sign in" 'any(e.get("c3") == "error" and e.get("text","").startswith("Codex is signed out") and "codex login" in e.get("text","") for e in log("c1"))'
