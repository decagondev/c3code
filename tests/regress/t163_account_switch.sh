# Another account's conversation (roadmap 163): Claude Code 2.1.341 stops before going on with a conversation started
# under another account or API key; c3code draws its words and its own fix (send again: the screenshot), and sending
# again goes on with it under this account (--allow-account-switch), that once.
fresh <<J
{"current":"a1","tabs":["a1"],"threads":[
 {"uid":"a1","title":"Alpha task","folder":"C:\\\\proj","mode":0,"provider":0,"session":"sess-old","model":"","created":$(now),"updated":$(now)}]}
J
rm -f "$W/proj/fake_claude_args.txt" "$W/proj/fake_startup_failure"
echo account_switch > "$W/proj/fake_startup_failure"
launch
sleep 3
composer "hello"; sleep 5
shot t163_account_switch
composer "again"; sleep 6
rm -f "$W/proj/fake_startup_failure"
finish
launch
sleep 3
composer "third"; sleep 6
finish
R='exec("def R(): return [e for e in log(\"a1\") if e.get(\"type\") == \"result\"]", globals())'
L='exec("def L(): return read(W + \"/proj/fake_claude_args.txt\").strip().splitlines()", globals())'
check "stopped: its result says why (another account's conversation)" "$R"' or R()[0].get("startup_failure_reason") == "account_switch_unconfirmed"'
check "the first start: no switch allowed" "$L"' or ("--resume sess-old" in L()[0] and "--allow-account-switch" not in L()[0])'
check "sent again: gone on with it under this account" "$L"' or any("--resume sess-old --allow-account-switch" in l for l in L())'
check "and it answers" "$R"' or R()[-1].get("is_error") is False or R()[-1].get("subtype") == "success"'
check "only that once: the next start doesn't pass it" "$L"' or ("--allow-account-switch" not in L()[-1] and "--resume" in L()[-1])'
