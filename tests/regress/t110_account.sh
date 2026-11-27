# Why Claude Code failed, and which account (roadmap 53a): the account it's signed in as, said as its session starts
# (Claude: from initialize's reply; Codex: account/read); an error code said with its fix, and Claude Code's own words
# for it not shown as a reply; when its sign-in ends, read from its turns (credential_expires_at): within a week, first
# in everything that needs you, though `claude auth status` gives no date.
EXP=$(python3 -c "import datetime; print((datetime.datetime.now(datetime.timezone.utc)+datetime.timedelta(days=5)).strftime('%Y-%m-%dT%H:%M:%S.000Z'))")
fresh <<J
{"current":"a1","tabs":["a1","c1"],"threads":[
 {"uid":"a1","title":"Alpha task","folder":"C:\\\\proj","mode":0,"provider":0,"session":"","model":"","created":$(now),"updated":$(now)},
 {"uid":"c1","title":"Codex task","folder":"C:\\\\proj","mode":2,"provider":1,"session":"","model":"","created":$(now),"updated":$(now)}]}
J
rm -f "$W"/proj/acc*.json
probe() { (cd "$W/proj" && wine 'C:\c3\acc_probe.exe' "$@" </dev/null >/dev/null 2>&1); sleep 0.3; }
launch FAKE_AUTH_JSON='{"loggedIn": true, "authMethod": "claude.ai"}' FAKE_ACCOUNT='{"email":"me@example.com","subscriptionType":"max","organization":"Acme","apiProvider":"firstParty"}' FAKE_CRED_EXPIRES="$EXP" FAKE_CODEX_ACCOUNT=1
sleep 3
composer "tidy up"; sleep 8
key ctrl+shift+a; sleep 1.5
probe 'C:\proj\acc1.json'
key Escape; sleep 0.5
key ctrl+Tab; sleep 2
composer "read it"; sleep 8
shot t110_account
finish
launch FAKE_AGENT_ERROR=billing_error
sleep 2
key ctrl+Tab; sleep 2   # (it opens on the Codex tab, the last one used)
composer "again"; sleep 5
shot t110_billing
finish
A='exec("def A(n): return json.loads(read(W + \"/proj/acc\" + str(n) + \".json\"))", globals())'
check "Claude Code's account, said as its session starts" 'any(e.get("c3") == "info" and e.get("text","") == "Claude Code is signed in as me@example.com (Claude Max, Acme)" for e in log("a1"))'
check "Codex's account, said as its session starts" 'any(e.get("c3") == "info" and e.get("text","") == "Codex is signed in as me@example.com (ChatGPT Plus)" for e in log("c1"))'
check "when its sign-in ends, from its turns: first in everything that needs you" "$A"' or (lambda l: l["items"] and l["items"][0]["name"].startswith("Sign in to Claude Code again soon") and "ends between" in l["items"][0]["name"])(A(1)["C3Inbox/list"])'
check "an error code, said with its fix" 'any(e.get("c3") == "error" and e.get("text","").startswith("Claude Code couldn\x27t bill its account (a payment, a plan or its credit), so it didn\x27t answer. Check the account\x27s billing") for e in log("a1"))'
check "said once" 'sum(1 for e in log("a1") if e.get("c3") == "error" and "bill its account" in e.get("text","")) == 1'
