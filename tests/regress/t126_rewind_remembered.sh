# A rewind the agent remembers (roadmap 67a): each turn's own ids are kept in the thread's log; a rewind to before a
# turn goes on from the agent's own session up to there: Claude Code resumes it as a fork, up to the last entry before
# that turn, checking it drops only that turn; Codex forks the thread and cuts the fork before that turn. If it refuses,
# the thread starts afresh with the conversation so far, said, and the message goes again.
fresh <<J
{"current":"a1","tabs":["a1","c1"],"threads":[
 {"uid":"a1","title":"Alpha task","folder":"C:\\\\proj","mode":0,"provider":0,"session":"","model":"","created":$(now),"updated":$(now)},
 {"uid":"c1","title":"Codex task","folder":"C:\\\\proj","mode":1,"provider":1,"session":"","model":"","created":$(now),"updated":$(now)}]}
J
rm -f "$W/proj/fake_claude_args.txt" "$W/proj/fake_claude_msgs.txt" "$W/proj/fake_codex_log.txt"
launch FAKE_STEPS=1
sleep 3
composer "first question"; sleep 5
composer "second question"; sleep 5
palette "rewind to before the last turn"; sleep 2
key Return; sleep 4          # Yes
key Return; sleep 6          # send the request, as it was put back
shot t126_rewind_claude
key ctrl+Tab; sleep 2        # (the Codex thread, after the original and its rewound one)
composer "edit the file"; sleep 5
composer "edit the file again"; sleep 5
palette "rewind to before the last turn"; sleep 2
key Return; sleep 4
key Return; sleep 6
shot t126_rewind_codex
finish
cp "$W/proj/fake_claude_msgs.txt" "$W/proj/msgs1.txt" 2>/dev/null; cp "$W/proj/fake_codex_log.txt" "$W/proj/cx1.txt" 2>/dev/null
launch FAKE_STEPS=1 FAKE_RESUME_REFUSE=1 FAKE_REVERT_FAIL=1
sleep 3
key ctrl+Tab; sleep 2        # (from Codex's rewound thread, the last tab, round to the Claude thread)
composer "third question"; sleep 5
palette "rewind to before the last turn"; sleep 2
key Return; sleep 4
key Return; sleep 8
key ctrl+Tab; sleep 2
key ctrl+Tab; sleep 2
composer "edit the file once more"; sleep 5
palette "rewind to before the last turn"; sleep 2
key Return; sleep 4
key Return; sleep 8
finish
T='exec("import re\ndef R(p): return [t for t in j[\"threads\"] if t[\"title\"].startswith(\"Rewound:\") and t.get(\"provider\") == p]\ndef I(t): return [e.get(\"text\",\"\") for e in log(t[\"uid\"]) if e.get(\"c3\") == \"info\"]", globals())'
check "each turn's own ids kept in the log (Claude Code: its session, its last entry before the turn, the turn's prompt)" 'any(e.get("c3") == "turn_ids" and e.get("before","").startswith("fake-a-") and len(e.get("prompt","")) == 36 for e in log("a1"))'
check "Codex: its thread and each turn's id" 'any(e.get("c3") == "turn_ids" and e.get("turn","").startswith("turn_") for e in log("c1"))'
check "Claude: the rewound thread goes on from its own session, up to there, checking it drops only that turn" 'any("--fork-session --resume-session-at fake-a-" in l and "--resume-drops-turn " in l for l in read(W + "/proj/fake_claude_args.txt").splitlines())'
check "said: before, and once it took; no account of the conversation sent" "$T"' or (R(0) and any("Claude Code goes on from its own session, up to there." in x for x in I(R(0)[0])) and "Claude Code went on from its own session, up to there: it remembers the conversation as it was." in I(R(0)[0]) and "Earlier in this conversation" not in read(W + "/proj/msgs1.txt"))'
check "Codex: the thread forked, then cut before that turn, before the message" "$T"' or "thread/fork" in read(W + "/proj/cx1.txt") and re.search(r"thread/revert.*\"beforeTurnId\":\"turn_\d+\"", read(W + "/proj/cx1.txt")) and read(W + "/proj/cx1.txt").index("thread/revert") < read(W + "/proj/cx1.txt").rindex("edit the file")'
check "and said once it took" "$T"' or (R(1) and "Codex went on from its own thread, up to there: it remembers the conversation as it was." in I(R(1)[0]))'
check "refused (Claude Code): said, why, and the message again with the conversation so far" "$T"' or (any(any(x.startswith("Claude Code couldn\x27t go on from its own session up to there (Resume rejected by --resume-drops-turn:") for x in I(t)) for t in R(0)) and "Earlier in this conversation" in read(W + "/proj/fake_claude_msgs.txt"))'
check "refused (Codex): said, why, and afresh" "$T"' or any(any(x.startswith("Codex couldn\x27t go on from its own thread up to there (no such turn in this thread)") for x in I(t)) for t in R(1))'
