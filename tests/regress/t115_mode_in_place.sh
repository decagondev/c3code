# The mode switched in place (roadmap 57a): in a Claude thread whose session is running, a mode chosen goes by
# set_permission_mode, said, with no restart (one initialize; the next message in the same session). In a Codex thread,
# the next turn/start carries the new approvalPolicy and sandboxPolicy, said at once; the picker isn't locked.
fresh <<J
{"current":"a1","tabs":["a1","c1"],"threads":[
 {"uid":"a1","title":"Alpha task","folder":"C:\\\\proj","mode":0,"provider":0,"session":"","model":"","created":$(now),"updated":$(now)},
 {"uid":"c1","title":"Codex task","folder":"C:\\\\proj","mode":1,"provider":1,"session":"","model":"","created":$(now),"updated":$(now)}]}
J
rm -f "$W/proj/input_p.txt" "$W/proj/fake_codex_log.txt" "$W"/proj/acc_p*.json
probe() { (cd "$W/proj" && wine 'C:\c3\acc_probe.exe' "$@" </dev/null >/dev/null 2>&1); sleep 0.3; }
launch FAKE_STEPS=1 FAKE_INPUT_LOG='C:\proj\input_p.txt'
sleep 3
composer "hello"; sleep 5
palette "accept edits mode"; sleep 3
composer "and now"; sleep 5
shot t115_mode_in_place
finish
launch FAKE_STEPS=1
sleep 3
key ctrl+Tab; sleep 2
composer "edit the file"; sleep 5
probe 'C:\proj\acc_p1.json'
palette "read only mode"; sleep 3
composer "look again"; sleep 5
finish
I='exec("def I(): return read(W + \"/proj/input_p.txt\")", globals())'
check "a Claude mode chosen while its session runs: set_permission_mode, said" "$I"' or ("{\"subtype\":\"set_permission_mode\",\"mode\":\"acceptEdits\"}" in I() and any(e.get("c3") == "info" and e.get("text","") == "Claude Code is in accept edits mode now, in place: the session goes on, with no restart." for e in log("a1")))'
check "no restart: one initialize, and the next message goes on in the same session" "$I"' or (I().count("\"subtype\":\"initialize\"") == 1 and "and now" in I())'
check "the thread keeps the mode" '[t for t in json.loads(read(APP + "/index.json"))["threads"] if t["uid"] == "a1"][0]["mode"] == 1'
check "Codex: said at once; its next turn/start carries the policy" 'any(e.get("text","").startswith("Codex works in read-only mode from your next message") for e in log("c1")) and "\"sandboxPolicy\":{\"type\":\"readOnly\"}" in read(W + "/proj/fake_codex_log.txt")'
check "the picker isn't locked while a session runs" 'any(isinstance(v, dict) and v.get("name","").startswith("Mode") and not (v.get("state", 1) & 1) for v in json.loads(read(W + "/proj/acc_p1.json")).values())'
