# Signing in from c3code (roadmap 52a): Claude Code through claude_authenticate (its page opened, then
# claude_oauth_wait_for_completion), Codex through account/login/start (its page, then account/login/completed), each
# said when it's done, with the account; one that didn't finish, said with why; from the command palette, from what
# needs you (Enter signs in), offered after a signed-out error; an ACP agent: its own sign-in command, in a terminal.
fresh <<J
{"current":"a1","tabs":["a1","g1"],"threads":[
 {"uid":"a1","title":"Alpha task","folder":"C:\\\\proj","mode":0,"provider":0,"session":"","model":"","created":$(now),"updated":$(now)},
 {"uid":"g1","title":"Grok task","folder":"C:\\\\proj","mode":0,"provider":2,"session":"","model":"","created":$(now),"updated":$(now)}]}
J
rm -f "$W"/proj/acc*.json "$APP/signin_opened.txt"
probe() { (cd "$W/proj" && wine 'C:\c3\acc_probe.exe' "$@" </dev/null >/dev/null 2>&1); sleep 0.3; }
waitfile() { for i in $(seq 1 40); do grep -q "$2" "$1" 2>/dev/null && return 0; sleep 0.5; done; return 1; }
launch C3CODE_NO_OPEN=1 FAKE_SIGNIN_MS=1500 FAKE_AUTH_JSON='{"loggedIn": false, "authMethod": "none"}'
sleep 3
palette "Sign in to Claude Code"
waitfile "$APP/signin_opened.txt" "fake=automatic" && cp "$APP/signin_opened.txt" "$W/proj/opened1.txt"
sleep 3
probe 'C:\proj\acc1.json'
palette "Sign in to Codex"
waitfile "$APP/signin_opened.txt" "auth.openai.com" && cp "$APP/signin_opened.txt" "$W/proj/opened2.txt"
sleep 3
probe 'C:\proj\acc2.json'
rm -f "$APP/signin_opened.txt"
key ctrl+shift+a; sleep 1.5               # what needs you: Claude Code isn't signed in
key Return
waitfile "$APP/signin_opened.txt" "fake=automatic" && cp "$APP/signin_opened.txt" "$W/proj/opened3.txt"
sleep 3
probe 'C:\proj\acc3.json'
key Escape; sleep 0.5
key ctrl+Tab; sleep 1.5                   # the Grok thread: its own sign-in, in a terminal
palette "Sign in to Grok"; sleep 1.5
probe 'C:\proj\acc4.json'
shot t111_signin
finish
launch C3CODE_NO_OPEN=1 FAKE_SIGNIN_MS=800 FAKE_SIGNIN_FAIL="Login timed out" FAKE_SIGNED_OUT=1
sleep 2
key ctrl+Tab; sleep 1.5                   # (back to the Claude thread)
composer "hello"; sleep 4
palette "Sign in to Claude Code"; sleep 4
probe 'C:\proj\acc5.json'
finish
A='exec("def A(n): return json.loads(read(W + \"/proj/acc\" + str(n) + \".json\"))", globals())'
ann() { echo "$A"' or (lambda a: '"$2"' in a["announcer"]["name"] + " | " + a["announcer"]["desc"])(A('"$1"'))'; }
check "Claude Code: its sign-in page opened (the automatic link)" '"fake=automatic" in read(W + "/proj/opened1.txt")'
check "and when it's done, said, with the account" "$(ann 1 '"Claude Code is signed in as me@example.com (Claude Max)."')"
check "Codex: its sign-in page opened" '"auth.openai.com" in read(W + "/proj/opened2.txt")'
check "and when it's done, said, with the account" "$(ann 2 '"Codex is signed in as me@example.com (ChatGPT Plus)."')"
check "what needs you: Enter signs in to Claude Code" '"fake=automatic" in read(W + "/proj/opened3.txt")'"$(echo " and ")""$A"' or "Claude Code is signed in" in A(3)["announcer"]["name"]'
check "an ACP agent: its own sign-in command, in a terminal" "$(ann 4 '"A terminal opened to sign in to Grok (grok)"')"
check "a signed-out error in a thread: signing in from c3code offered" 'any(e.get("c3") == "info" and e.get("text","") == "Or sign in from c3code: Ctrl+K, then Sign in to Claude Code." for e in log("a1"))'
check "a sign-in that didn't finish: said, with why" "$(ann 5 '"Signing in to Claude Code didn\x27t finish (Login timed out)"')"
