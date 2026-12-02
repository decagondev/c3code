# A message sent while it works, taken back while it waits (roadmap 88a): Claude Code takes a message sent while it works
# in at its next step; until then "Take back the message sent while it works" in Ctrl+K asks it to drop it
# (cancel_async_message, by the message's uuid). Taken back, it's said and the text is back in the message box; sent again,
# it's taken in and said; if Claude Code had just taken it in, it's too late, and that's said.
fresh <<J
{"current":"a1","tabs":["a1"],"threads":[
 {"uid":"a1","title":"Alpha task","folder":"C:\\\\proj","mode":0,"provider":0,"session":"","model":"","created":$(now),"updated":$(now)}]}
J
rm -f "$W/proj/input_b.txt" "$W/proj/input_b2.txt"
launch FAKE_STREAM_MS=1500 FAKE_STEPS=4 FAKE_INPUT_LOG='C:\proj\input_b.txt'
sleep 3
composer "hello"; sleep 1.5
composer "use port 8080"; sleep 1
palette "take back the message"; sleep 2
shot t146_taken_back
key Return; sleep 16
shot t146_taken_in
finish
launch FAKE_STREAM_MS=1500 FAKE_STEPS=4 FAKE_UNSTEER_LATE=1 FAKE_INPUT_LOG='C:\proj\input_b2.txt'
sleep 3
composer "hello again"; sleep 1.5
composer "use port 7070"; sleep 1
palette "take back the message"; sleep 26
finish
I='exec("def I(f=\"input_b.txt\"): return read(W + \"/proj/\" + f)\ndef N(): return [e.get(\"text\",\"\") for e in log(\"a1\") if e.get(\"c3\") == \"info\"]", globals())'
check "sent with its uuid, then taken back by it" "$I"' or (I().count("\"content\":\"use port 8080\"") == 2 and "\"subtype\":\"cancel_async_message\"" in I() and I()[I().index("\"content\":\"use port 8080\""):].split("\n")[0].count("\"uuid\":\"") == 1)'
check "taken back: said, and back in the message box" "$I"' or any(x.startswith("Taken back: Claude Code hadn\x27t taken it in, so it isn\x27t part of the conversation. It\x27s back in the message box: use port 8080") for x in N())'
check "sent again from the message box: taken in, and said" "$I"' or (any(x == "Claude Code took in your message: use port 8080" for x in N()) and sum(1 for e in log("a1") if "Taking that into account: use port 8080" in json.dumps(e)) == 1)'
check "too late: said, and it was taken in" "$I"' or ("\"subtype\":\"cancel_async_message\"" in I("input_b2.txt") and any(x == "Too late to take it back: Claude Code had just taken it in. use port 7070" for x in N()) and any("Taking that into account: use port 7070" in json.dumps(e) for e in log("a1")))'
