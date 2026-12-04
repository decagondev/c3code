# A question on the side, to Codex (roadmap 94): "/btw" in a Codex thread, while it works, is asked on a fork of the
# thread that Codex never saves (ephemeral), read-only and asking nothing, after the side conversation's boundary; the
# turn goes on; the answer is shown set apart and never sent as a message; the fork's steps and tokens aren't the
# thread's; the fork is closed; the next goes with the first as its history. A thread with nothing in it yet is said so.
fresh <<J
{"current":"c1","tabs":["c1"],"threads":[{"uid":"c1","title":"C","folder":"C:\\\\proj","mode":1,"provider":1,"session":"","model":"","has_messages":false,"created":$(now),"updated":$(now)}]}
J
rm -f "$W/proj/fake_codex_side.txt"
launch
sleep 3
composer "work while I ask"; sleep 1.5
composer "/btw what is running"; sleep 5
shot t151_codex_side
palette "ask on the side"; sleep 0.5
typ "and after that"; key Return; sleep 5
finish
launch FAKE_CODEX_SIDE_NEW=1
sleep 3
composer "/btw anything yet"; sleep 5
finish
I='exec("def F(): return read(W + \"/proj/fake_codex_side.txt\")\ndef S(): return [e for e in log(\"c1\") if e.get(\"c3\") == \"side\"]", globals())'
check "while it works: forked, never saved, read-only, asking nothing; the boundary put in; asked on the fork" "$I"' or ("\"method\":\"thread/fork\"" in F() and "\"ephemeral\":true" in F() and "\"sandbox\":\"read-only\"" in F() and "\"approvalPolicy\":\"never\"" in F() and "Side conversation boundary" in F() and "\"threadId\":\"th_side1\"" in F() and "what is running" in F())'
check "its answer, set apart, with the question; the turn went on and ended as its own" "$I"' or (S()[0]["question"] == "what is running" and S()[0]["text"] == "Codex on the side: what is running (apart, 0 before)" and not S()[0].get("failed") and any("The tests pass." in json.dumps(e) for e in log("c1")))'
check "never a message; the fork's step and tokens aren't the thread's" "$I"' or (not any(e.get("c3") not in ("side", "info") and "what is running" in json.dumps(e) for e in log("c1")) and not any("rg --files" in json.dumps(e) for e in log("c1")) and all(next(t for t in j["threads"] if t["uid"] == "c1").get(k, 0) not in (77777, 77000, 88888) for k in ("ctx_used", "ctx_window")))'
check "closed after: thread/unsubscribe for the fork" "$I"' or F().count("\"thread/unsubscribe\"") == 2'
check "from Ctrl+K: the next, with the first as its history" "$I"' or S()[1]["text"] == "Codex on the side: and after that (apart, 1 before)"'
check "a thread with nothing in it yet: said so" "$I"' or (S()[2]["failed"] is True and S()[2]["text"] == "There\x27s nothing in this thread to ask about yet: send Codex a message first.")'
