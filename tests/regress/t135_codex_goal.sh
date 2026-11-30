# Codex's own goal (roadmap 77a): "Give Codex a goal..." takes the goal from the message box, asks for a token budget,
# and sends it (thread/goal/set, from you); Codex starts working toward it by itself (its own turn: the thread is
# busy, and what's running now says the goal's use so far); its status is said in the thread as it changes (complete,
# here); "Clear Codex's goal" clears it.
fresh <<J
{"current":"c1","tabs":["c1"],"threads":[
 {"uid":"c1","title":"Codex task","folder":"C:\\\\proj","mode":1,"provider":1,"session":"","model":"","created":$(now),"updated":$(now)}]}
J
rm -f "$W/proj/fake_codex_goal.txt" "$W"/proj/menu*.txt "$W"/proj/acc_g*.json
probe() { (cd "$W/proj" && wine 'C:\c3\acc_probe.exe' "$@" </dev/null >/dev/null 2>&1); }
launch C3_TEST_MENU_DUMP='C:\proj\menu.txt'
sleep 3
composer "edit the file"; sleep 5
click 700 760; typ "List the files here"; sleep 0.5
palette "give codex a goal"; sleep 2
cp "$W/proj/menu.txt" "$W/proj/menu1.txt"
key Down; sleep 0.3; key Down; sleep 0.3; key Return; sleep 0.5    # up to 100,000 tokens
for i in $(seq 1 10); do probe "C:\\proj\\acc_g$i.json"; sleep 0.4; done
sleep 4
palette "clear codex's goal"; sleep 0.5; key Return; sleep 2
shot t135_codex_goal
finish
E='exec("def I(): return [e.get(\"text\",\"\") for e in log(\"c1\") if e.get(\"c3\") == \"info\"]\nimport glob\ndef R(): return [json.loads(open(f).read())[\"status\"][\"name\"] for f in sorted(glob.glob(W + \"/proj/acc_g[0-9]*.json\")) if os.path.getsize(f) > 0]", globals())'
check "a token budget asked" '[l.split("\t")[0] for l in read(W + "/proj/menu1.txt").splitlines()] == ["No token budget", "Up to 100,000 tokens", "Up to 500,000 tokens", "Up to 2,000,000 tokens"]'
check "sent: the goal from the message box, its budget, from you" '"\"objective\":\"List the files here\"" in read(W + "/proj/fake_codex_goal.txt") and "\"tokenBudget\":100000" in read(W + "/proj/fake_codex_goal.txt") and "\"origin\":\"user\"" in read(W + "/proj/fake_codex_goal.txt")'
check "Codex works toward it by itself: what's running now says its use so far" "$E"' or any("Codex\x27s goal: " in s and "tokens of 100,000" in s for s in R())'
check "its status said as it changed: complete" "$E"' or "Codex says its goal is complete: List the files here (13,000 tokens of 100,000, 7 s)." in I()'
check "cleared" "$E"' or ("thread/goal/clear" in read(W + "/proj/fake_codex_goal.txt") and "Codex\x27s goal is cleared." in I())'
