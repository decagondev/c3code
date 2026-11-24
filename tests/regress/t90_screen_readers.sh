# Screen readers (ui/accessible.c, roadmap 30a): from another process, as Narrator and NVDA do (tests/acc_probe.c),
# c3code's own lists give names, roles and states: the thread list (an outline: its project, its threads, the current one
# selected), the tabs, the palette (the one Enter runs has the focus; the arrows move it); the conversation, the message
# box and the agent picker are named; the announcer says a turn ended (the thread's title by then: its first message);
# a thread opens by its default action.
fresh <<J
{"current":"a1","tabs":["a1","b1"],"threads":[
 {"uid":"a1","title":"Alpha task","folder":"C:\\\\proj","mode":0,"provider":0,"session":"","model":"","created":$(now),"updated":$(now)},
 {"uid":"b1","title":"Beta task","folder":"C:\\\\proj","mode":0,"provider":0,"session":"","model":"","created":$(( $(now) - 60 )),"updated":$(( $(now) - 60 ))}]}
J
rm -f "$W"/proj/acc*.json
launch
sleep 2
probe() { (cd "$W/proj" && wine 'C:\c3\acc_probe.exe' "$@" </dev/null >/dev/null 2>&1); sleep 0.3; }
probe 'C:\proj\acc1.json'
composer "hello there"; sleep 8
probe 'C:\proj\acc2.json'
probe 'C:\proj\acc3.json' do C3Sidebar "Beta task"
key ctrl+k; sleep 0.8; typ "plain lang"; sleep 0.8

probe 'C:\proj\acc4.json'
key Down; sleep 0.5
probe 'C:\proj\acc5.json'
key Escape; sleep 0.5
shot t90_screen_readers
finish
A='exec("def A(n): return json.loads(read(W + \"/proj/acc\" + str(n) + \".json\"))", globals())'
check "the thread list: an outline named Threads; its threads named, described, the current one selected; New thread a button" "$A"' or (lambda s: s["name"] == "Threads" and s["role"] == 35 and any(i["name"] == "Alpha task" and i["role"] == 36 and i["state"] & 2 and i["value"] == "2" and i["action"] == "Open" and "Claude" in i["desc"] for i in s["items"]) and any(i["name"] == "Beta task" and not i["state"] & 2 for i in s["items"]) and any(i["name"] == "New thread" and i["role"] == 43 for i in s["items"]))(A(1)["sidebar"])'
check "the thread list: its group (project or section) an expanded level-1 item" "$A"' or any(i["role"] == 36 and i["value"] == "1" and i["state"] & 0x200 and i["action"] == "Collapse" for i in A(1)["sidebar"]["items"])'
check "the tabs: a page tab list; the current tab selected; then New thread" "$A"' or (lambda t: t["name"] == "Open threads" and t["role"] == 60 and [i["name"] for i in t["items"]] == ["Alpha task", "Beta task", "New thread"] and t["items"][0]["state"] & 2 and t["items"][0]["role"] == 37 and not t["items"][1]["state"] & 2)(A(1)["tabs"])'
check "named: the conversation, the message box, the agent picker" "$A"' or (A(1)["conversation"]["name"] == "Conversation" and any(v.get("name") == "Message to the agent" for v in A(1).values() if isinstance(v, dict)) and any(str(v.get("name", "")).startswith("Agent: ") for v in A(1).values() if isinstance(v, dict)))'
check "the announcer: a turn that ended, said" "$A"' or (lambda a: a["role"] == 8 and "hello there: Claude finished its turn." in a["name"] + " | " + a["desc"])(A(2)["announcer"])'
check "a thread opens by its default action (a screen reader's): Beta selected, in the list and the tabs; kept" "$A"' or (A(3)["did"] == 1 and any(i["name"] == "Beta task" and i["state"] & 2 for i in A(3)["sidebar"]["items"]) and A(3)["tabs"]["items"][1]["state"] & 2 and j["current"] == "b1")'
check "the palette: a list of what matches; the one Enter runs has the focus; its box named" "$A"' or (lambda p: p["name"] == "Commands and threads" and p["role"] == 33 and p["focus"] == 1 and p["items"] and p["items"][0]["state"] & 6 == 6 and "lain language" in p["items"][0]["name"] and any(str(v.get("name", "")).startswith("Command palette") for v in A(4).values() if isinstance(v, dict)))(A(4)["palette"])'
check "the palette: Down moves the focus to the next" "$A"' or (lambda p: len(p["items"]) < 2 or (p["focus"] == 2 and p["items"][1]["state"] & 4 and not p["items"][0]["state"] & 4))(A(5)["palette"])'
