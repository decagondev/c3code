# The agents' own commands and skills in the "/" menu (roadmap 48a): Claude Code's commands from its handshake (each with
# its description and argument hint) after your saved prompts; choosing one puts it in the message box; a command it
# answers itself (/usage) has its answer in the thread. Codex's skills (the ones that are on) there too, and one chosen
# goes to Codex as the skill.
fresh <<J
{"current":"a1","tabs":["a1","c1"],"threads":[
 {"uid":"a1","title":"Alpha task","folder":"C:\\\\proj","mode":0,"provider":0,"session":"","model":"","created":$(now),"updated":$(now)},
 {"uid":"c1","title":"Codex task","folder":"C:\\\\proj","mode":2,"provider":1,"session":"","model":"","created":$(now),"updated":$(now)}]}
J
rm -f "$W"/proj/acc_k*.json "$W/proj/fake_codex_skills.txt" "$W/proj/fake_claude_msgs.txt"
probe() { (cd "$W/proj" && wine 'C:\c3\acc_probe.exe' "$@" </dev/null >/dev/null 2>&1); sleep 0.3; }
launch FAKE_COMMANDS=1 FAKE_CODEX_SKILLS=1 FAKE_STEPS=1
sleep 3
composer "hi"; sleep 5                  # (its session starts: the commands come)
click 700 760; typ "/re"; sleep 1
probe 'C:\proj\acc_k1.json'
shot t106_agent_commands
key Down; sleep 0.3; key Return; sleep 0.8   # past your saved /review, to Claude Code's /review-pr
typ "12"; key Return; sleep 5           # (in the message box, then sent)
composer "/usage"; sleep 0.5; key Return; sleep 5   # (Enter in the menu puts it in the message box; Enter again sends it)
key ctrl+Tab; sleep 2                   # the Codex thread
composer "hi"; sleep 4
key alt+a; sleep 3; key alt+a; sleep 5  # (its first turn asks: allowed)
click 700 760; typ "/pdf"; sleep 1
probe 'C:\proj\acc_k3.json'
key Return; sleep 0.5; typ "summarise spec.pdf"; key Return; sleep 6
finish
A='exec("def A(n): return json.loads(read(W + \"/proj/acc_k\" + str(n) + \".json\"))", globals())'
check "Claude Code's commands in the menu, after your saved prompts, with what each does" "$A"' or (lambda p: any(i["name"] == "/review-pr <number>" and "Review a pull request" in i["desc"] for i in p["items"]) and p["items"][0]["name"] == "/review" and p["items"][-1]["name"] == "Edit saved prompts")(A(1)["C3Slash"])'
check "one chosen: in the message box, for you to go on (and sent as you finished it)" '"/review-pr 12" in read(W + "/proj/fake_claude_msgs.txt")'
check "a command it answers itself: its answer in the thread, its lines kept" 'any(e.get("c3") == "command_output" and e.get("text","") == "Plan usage  \n5-hour limit: 42% used  \nWeekly limit: 10% used" for e in log("a1"))'
check "Codex's skills in the menu (the ones that are on)" "$A"' or (lambda p: any(i["name"] == "$pdf-reader" and "Read and summarise PDF files" in i["desc"] for i in p["items"]) and not any("old-skill" in i["name"] for i in p["items"]))(A(3)["C3Slash"])'
check "one chosen goes to Codex as the skill" '"\"name\":\"pdf-reader\"" in read(W + "/proj/fake_codex_skills.txt") and "SKILL.md" in read(W + "/proj/fake_codex_skills.txt")'
