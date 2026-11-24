# Screen readers, part two (ui/accessible.c, roadmap 30b): c3code's other windows, read from another process as a screen
# reader does (tests/acc_probe.c): the board (its buttons, then cards that say their column; the arrows move the focus),
# the review panel's changed files, the outline, the loops board and the inbox (owner-drawn lists, named), the spending
# chart as a list, the trace viewer (the totals, the turns, the chosen one's details), and the slash-command popup
# (the one Enter picks has the focus while you type).
. "$ROOT/tests/regress/repo.sh"
make_repo changed || { echo "  FAIL  no Git for Windows in the prefix"; FAILS=$((FAILS + 1)); return 0 2>/dev/null || exit 0; }
printf 'notes\n' > "$W/rtest/notes.txt"
fresh <<J
{"current":"r1","tabs":["r1"],"threads":[
 {"uid":"r1","title":"Readers","folder":"C:\\\\rtest","mode":0,"provider":0,"session":"","model":"","created":$(now),"updated":$(now)}]}
J
rm -f "$W"/proj/acc*.json
launch
sleep 2
probe() { (cd "$W/proj" && wine 'C:\c3\acc_probe.exe' "$@" </dev/null >/dev/null 2>&1); sleep 0.3; }
back() { xdotool windowactivate --sync "$WID" 2>/dev/null; sleep 0.6; }
composer "hello there"; sleep 8
click 700 760; typ "/"; sleep 1   # (the slash popup first: the other windows would cover the message box)
probe 'C:\proj\acc_slash1.json'
key Down; sleep 0.5
probe 'C:\proj\acc_slash2.json'
key Escape; sleep 0.3; key ctrl+a; key BackSpace
palette "Board"; sleep 2; key Down; sleep 0.6
probe 'C:\proj\acc_board.json'
key Escape; back
palette "Review changes"; sleep 3
probe 'C:\proj\acc_review.json'
back; key Escape; back
palette "Outline of this thread"; sleep 2
probe 'C:\proj\acc_outline.json'
back
palette "Loops"; sleep 2
probe 'C:\proj\acc_loops.json'
back
palette "Spending"; sleep 4
probe 'C:\proj\acc_spend.json'
back
palette "Traces: open the viewer"; sleep 3
probe 'C:\proj\acc_traces.json'
back
shot t91_screen_readers_more
finish
A='exec("def A(n): return json.loads(read(W + \"/proj/acc_\" + n + \".json\"))", globals())'
check "the board: a list named Board; the project filter and + Card, then the card, which says its column" "$A"' or (lambda b: b["name"] == "Board" and b["role"] == 33 and b["items"][0]["name"] == "Project" and b["items"][0]["value"] == "All projects" and b["items"][1]["name"] == "Add a card" and any(i["name"] == "hello there" and i["role"] == 34 and i["desc"].split(",")[0] in ("Done", "Review", "Working", "Needs you") and ", 1 of 1;" in i["desc"] for i in b["items"][3:]))(A("board")["C3Board"])'
check "the board: Down gave the card the focus (a screen reader says it)" "$A"' or (lambda b: b["focus"] == 4 and b["items"][3]["state"] & 4)(A("board")["C3Board"])'
check "the review panel: the changed files named, each saying how it changed" "$A"' or (lambda l: l["name"] == "Changed files" and any(i["name"] == "app.js" and i["desc"].startswith("modified; 1 added, 1 removed") for i in l["items"]) and any(i["name"] == "notes.txt" and i["desc"].startswith("new") for i in l["items"]))(A("review")["C3Review/list"])'
check "the outline: the request, numbered" "$A"' or any(i["name"] == "1. hello there" for i in A("outline")["C3Outline/list"]["items"])'
check "the loops board: its list named Loops" "$A"' or A("loops")["C3Loops/list"]["name"] == "Loops"'
check "the spending chart as a list: the 30 days total, then each day" "$A"' or (lambda s: s["name"] == "Spending" and s["items"][0]["name"].startswith("Last 30 days: $") and len(s["items"]) >= 31 and all(": $" in i["name"] and i["name"][4] == "-" for i in s["items"][1:31]))(A("spend")["C3Spending"])'
check "the trace viewer: a list named Traces; the totals first; the chosen turn's details last" "$A"' or (lambda t: t["name"] == "Traces" and t["items"][0]["role"] == 41 and t["items"][-1]["name"] == "The chosen turn")(A("traces")["C3Traces"])'
check "the slash popup: saved prompts named; the first has the focus while you type" "$A"' or (lambda p: p["name"] == "Saved prompts" and p["items"][0]["name"].startswith("/") and p["focus"] == 1 and p["items"][-1]["name"] == "Edit saved prompts")(A("slash1")["C3Slash"])'
check "the slash popup: Down moves the focus" "$A"' or A("slash2")["C3Slash"]["focus"] == 2'
