# A question on the side (roadmap 87a): "/btw" and a question in the message box, or "Ask Claude Code on the side..." in
# Ctrl+K, asks Claude Code (side_question) while it works or between turns. The turn goes on; the question and its
# answer are shown set apart and never sent as a message; the earlier ones go with the next as its history; a second
# waits for the first. Codex threads say it's Claude Code's; a session that isn't running is started first; an error
# is said.
fresh <<J
{"current":"a1","tabs":["a1","c1"],"threads":[
 {"uid":"a1","title":"Alpha task","folder":"C:\\\\proj","mode":0,"provider":0,"session":"","model":"","created":$(now),"updated":$(now)},
 {"uid":"c1","title":"Codex task","folder":"C:\\\\proj","mode":1,"provider":1,"session":"","model":"","created":$(now),"updated":$(now)}]}
J
rm -f "$W/proj/input_s.txt" "$W/proj/input_s2.txt"
launch FAKE_STREAM_MS=400 FAKE_STEPS=3 FAKE_SIDE_MS=5000 FAKE_INPUT_LOG='C:\proj\input_s.txt'
sleep 3
composer "hello"; sleep 1.5
composer "/btw what word"; sleep 0.3
composer "/btw and then"; sleep 20
shot t145_side_while_working
palette "ask claude code on the side"; sleep 0.5
typ "between turns"; key Return; sleep 8
shot t145_side_between_turns
key ctrl+Tab; sleep 2
composer "/btw hi there"; sleep 2
finish
launch FAKE_SIDE_FAIL='side_question: not now' FAKE_INPUT_LOG='C:\proj\input_s2.txt'
sleep 3
key ctrl+Tab; sleep 2   # (it opens on the Codex thread, the one last shown)
composer "/btw once more"; sleep 8
finish
I='exec("def I(f=\"input_s.txt\"): return read(W + \"/proj/\" + f)\ndef S(): return [e for e in log(\"a1\") if e.get(\"c3\") == \"side\"]", globals())'
check "while it works: asked, with no history, and the turn went on (one turn)" "$I"' or ("\"subtype\":\"side_question\",\"question\":\"what word\",\"history\":[]" in I() and sum(1 for e in log("a1") if e.get("type") == "result") == 1)'
check "never sent as a message" "$I"' or not any(x in I() for x in ("\"content\":\"/btw", "\"content\":\"what word", "\"text\":\"/btw", "\"text\":\"what word"))'
check "its answer, set apart, with the question" "$I"' or (S()[0]["question"] == "what word" and S()[0]["text"] == "Side answer to: what word (0 before)" and not S()[0].get("failed"))'
check "a second one waited, then went with the first as its history" "$I"' or (any(e.get("text","") == "This question on the side waits for the one before it to be answered." for e in log("a1")) and S()[1]["text"] == "Side answer to: and then (1 before)" and I().index("\"question\":\"and then\"") > I().index("\"question\":\"what word\""))'
check "from Ctrl+K, between turns: the message box, then asked" "$I"' or S()[2]["text"] == "Side answer to: between turns (2 before)"'
check "a Codex thread: said it is Claude Code's, nothing sent" "$I"' or (any("A question on the side is Claude Code\x27s" in e.get("text","") for e in log("c1")) and not any(e.get("c3") == "side" for e in log("c1")))'
check "its session not running: started (resumed), then asked; an error said" "$I"' or ("\"question\":\"once more\"" in I("input_s2.txt") and S()[3]["failed"] is True and S()[3]["text"] == "side_question: not now")'
