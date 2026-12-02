# How full, by Claude Code's own measure (roadmap 85a): after each turn c3code asks Claude Code (get_context_usage) for
# its window and where it compacts; the meter names both, the result's model window (200K here) gives way to it, and the
# "getting full" offer comes near where it compacts, or at 80% when it won't compact by itself.
fresh <<J
{"current":"a1","tabs":["a1"],"threads":[
 {"uid":"a1","title":"Alpha task","folder":"C:\\\\proj","mode":0,"provider":0,"session":"","model":"","created":$(now),"updated":$(now)}]}
J
rm -f "$W/proj/input_x.txt"
echo "168000 400000 367000" > "$W/proj/fake_context"
launch FAKE_STEPS=1 FAKE_INPUT_LOG='C:\proj\input_x.txt'
sleep 3
composer "hello"; sleep 9
shot t143_context_own_measure
cp "$APP/index.json" "$W/proj/index1.json"
echo "340000 400000 367000" > "$W/proj/fake_context"
composer "more"; sleep 9
shot t143_context_compacts_soon
cp "$APP/index.json" "$W/proj/index2.json"
echo "330000 400000 -1" > "$W/proj/fake_context"
composer "and more"; sleep 9
shot t143_context_wont_compact
finish
rm -f "$W/proj/fake_context"
T='exec("def T(f): return next(t for t in json.load(open(W + \"/proj/\" + f))[\"threads\"] if t[\"uid\"] == \"a1\")", globals())'
check "asked Claude Code after the turn: get_context_usage, as c3-fill" '"\"request_id\":\"c3-fill\"" in read(W + "/proj/input_x.txt")'
check "its own window and where it compacts kept, not the result's 200K" "$T"' or (T("index1.json")["ctx_window"] == 400000 and T("index1.json")["ctx_compact"] == 367000 and T("index1.json").get("ctx_own") is True and T("index1.json")["ctx_used"] == 168000)'
check "the next turn: its count again" "$T"' or T("index2.json")["ctx_used"] == 340000'
check "it won't compact: said so, and kept" 'next(t for t in j["threads"] if t["uid"] == "a1")["ctx_compact"] == -1'
