# A message while it works (roadmap 61a): while a Claude or Codex thread works, Enter sends the message into the running
# turn instead of queueing it: Claude Code with priority "next", Codex with turn/steer (its turn's id); it's said, and
# the agent takes it in that turn. If Codex says its turn had just ended, the message goes as the next one.
fresh <<J
{"current":"a1","tabs":["a1","c1"],"threads":[
 {"uid":"a1","title":"Alpha task","folder":"C:\\\\proj","mode":0,"provider":0,"session":"","model":"","created":$(now),"updated":$(now)},
 {"uid":"c1","title":"Codex task","folder":"C:\\\\proj","mode":1,"provider":1,"session":"","model":"","created":$(now),"updated":$(now)}]}
J
rm -f "$W/proj/input_t.txt" "$W/proj/fake_codex_log.txt"
launch FAKE_STREAM_MS=400 FAKE_STEPS=3 FAKE_INPUT_LOG='C:\proj\input_t.txt'
sleep 3
composer "hello"; sleep 1.5
composer "use port 8080"; sleep 16
key ctrl+Tab; sleep 2
composer "work slowly"; sleep 3
composer "also the docs"; sleep 4
shot t121_steer
finish
launch FAKE_CODEX_STEER_FAIL=1
sleep 3
composer "work slowly"; sleep 3
composer "and the tests"; sleep 6
finish
I='exec("def I(): return read(W + \"/proj/input_t.txt\")", globals())'
check "Claude: sent into the running turn, with priority next" "$I"' or ("\"content\":\"use port 8080\"" in I() and "\"priority\":\"next\"" in I())'
check "said, in the thread, and taken in that turn (one turn)" 'any(e.get("c3") == "info" and e.get("text","") == "Sent while it works: it takes it at its next step." for e in log("a1")) and any("Taking that into account: use port 8080" in json.dumps(e) for e in log("a1")) and not any(e.get("text","").startswith("Queued: use port") for e in log("a1")) and sum(1 for e in log("a1") if e.get("type") == "result") == 1'
check "Codex: turn/steer with its turn's id, taken in that turn" '"\"method\":\"turn/steer\"" in read(W + "/proj/fake_codex_log.txt") and "\"expectedTurnId\":\"turn_" in read(W + "/proj/fake_codex_log.txt") and any("Taking that into account: also the docs" in json.dumps(e) for e in log("c1"))'
check "its turn had just ended: said, and it goes as the next message" 'any(e.get("text","") == "That turn had just ended, so it goes as your next message." for e in log("c1")) and read(W + "/proj/fake_codex_log.txt").count("\"text\":\"and the tests\"") >= 2'
