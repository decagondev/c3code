# A model or an effort switched in place (roadmap 55a): in a Claude thread whose session is running, a model chosen
# goes by set_model and an effort by apply_flag_settings (then get_settings, which says what it applied), with no
# restart: the session goes on (one initialize, one process); a model it refuses is said with why, and the thread
# stays on the model it had.
fresh <<J
{"current":"a1","tabs":["a1"],"threads":[
 {"uid":"a1","title":"Alpha task","folder":"C:\\\\proj","mode":0,"provider":0,"session":"","model":"","created":$(now),"updated":$(now)}]}
J
rm -f "$W/proj/input_m.txt"
launch FAKE_STEPS=1 FAKE_INPUT_LOG='C:\proj\input_m.txt'
sleep 3
composer "hello"; sleep 5
palette "choose model"; sleep 3; click 880 197; sleep 3                       # Sonnet (the menu, at its place on the test screen)
palette "choose model"; sleep 3; click 880 249; sleep 2                       # Custom model id...
typ "nope-1"; key Return; sleep 3
palette "choose model"; sleep 3; click 880 342; sleep 3                       # High
shot t113_model_in_place
composer "and now"; sleep 5
finish
I='exec("def I(): return read(W + \"/proj/input_m.txt\")", globals())'
check "a model chosen: set_model, said, and the session goes on" "$I"' or ("{\"subtype\":\"set_model\",\"model\":\"sonnet\"}" in I() and any(e.get("c3") == "info" and e.get("text","") == "Claude Code switched to sonnet in place: the session goes on, with no restart." for e in log("a1")))'
check "one it refuses: said with why; the thread stays on the model it had" "$I"' or (any(e.get("c3") == "error" and e.get("text","") == "Claude Code didn\x27t switch to nope-1: there\x27s no such model for it. It stays on the model it had." for e in log("a1")) and [t for t in json.loads(read(APP + "/index.json"))["threads"] if t["uid"] == "a1"][0]["model_sel"] == "sonnet" and [t for t in json.loads(read(APP + "/index.json"))["threads"] if t["uid"] == "a1"][0]["model"] == "sonnet")'
check "an effort chosen: apply_flag_settings, what it applied checked, said" "$I"' or ("\"effortLevel\":\"high\"" in I() and "\"get_settings\"" in I() and any(e.get("c3") == "info" and e.get("text","").startswith("Claude Code\x27s effort is high now, in place") for e in log("a1")))'
check "no restart: one initialize, and the next message goes on in the same session" "$I"' or (I().count("\"subtype\":\"initialize\"") == 1 and "and now" in I())'
