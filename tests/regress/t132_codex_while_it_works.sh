# What Codex says while it works (roadmap 74a): an MCP tool's progress, with the step, in what's running now; while it
# holds the reply for a safety check, the status line says so, with its reasons; a faster model it names is said once
# in the thread; nothing once the reply comes. Read through the status bar, as a screen reader would.
fresh <<J
{"current":"c1","tabs":["c1"],"threads":[
 {"uid":"c1","title":"Codex task","folder":"C:\\\\proj","mode":1,"provider":1,"session":"","model":"","created":$(now),"updated":$(now)}]}
J
rm -f "$W"/proj/acc_w*.json
probe() { (cd "$W/proj" && wine 'C:\c3\acc_probe.exe' "$@" </dev/null >/dev/null 2>&1); }
launch
sleep 3
composer "search the issues for the login bug"
for i in $(seq 1 24); do probe "C:\\proj\\acc_w$i.json"; sleep 0.4; done
shot t132_codex_while_it_works
sleep 3
probe 'C:\proj\acc_wdone.json'
finish
R='exec("import glob\ndef R(): return [json.loads(open(f).read())[\"status\"][\"name\"] for f in sorted(glob.glob(W + \"/proj/acc_w[0-9]*.json\")) if os.path.getsize(f) > 0]\ndef I(): return [e.get(\"text\",\"\") for e in log(\"c1\") if e.get(\"c3\") == \"info\"]", globals())'
check "an MCP tool's progress, with the step" "$R"' or any("Running MCP github.search_issues: Fetched 80 of 120 issues" in s for s in R())'
check "the reply held for a safety check, with why" "$R"' or any("Codex is checking the reply before it shows it (cyber)" in s for s in R())'
check "a faster model, said once in the thread" "$R"' or I().count("Codex holds gpt-6.2-sol\x27s replies for a safety check before it shows them; gpt-6.2-sol-mini\x27s aren\x27t held this way.") == 1'
check "the reply came: nothing said" 'read(W + "/proj/acc_wdone.json") and "checking the reply" not in json.loads(read(W + "/proj/acc_wdone.json"))["status"]["name"]'
