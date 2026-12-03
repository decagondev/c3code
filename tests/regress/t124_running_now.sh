# What's running now (roadmap 66a): while a step runs, the status line says so after the turn's time: a hook while it
# runs, with its last line of output as it comes (92); then the step, with its seconds so far (Claude Code's tool_progress) or a Codex command's last line of output
# as it comes; nothing once it's done. The status line is a status bar for a screen reader (read here through it).
fresh <<J
{"current":"a1","tabs":["a1","c1"],"threads":[
 {"uid":"a1","title":"Alpha task","folder":"C:\\\\proj","mode":0,"provider":0,"session":"","model":"","created":$(now),"updated":$(now)},
 {"uid":"c1","title":"Codex task","folder":"C:\\\\proj","mode":1,"provider":1,"session":"","model":"","created":$(now),"updated":$(now)}]}
J
rm -f "$W"/proj/acc_r*.json
probe() { (cd "$W/proj" && wine 'C:\c3\acc_probe.exe' "$@" </dev/null >/dev/null 2>&1); }
launch FAKE_PROGRESS=1 FAKE_STEPS=1
sleep 3
composer "build it"
for i in $(seq 1 22); do probe "C:\\proj\\acc_ra$i.json"; sleep 0.5; done
shot t124_running_claude
key ctrl+Tab; sleep 2
composer "run the build"
for i in $(seq 1 22); do probe "C:\\proj\\acc_rc$i.json"; sleep 0.5; done
shot t124_running_codex
sleep 3
probe 'C:\proj\acc_rdone.json'
finish
R='exec("import glob, re\ndef R(p): return [json.loads(open(f).read())[\"status\"][\"name\"] for f in sorted(glob.glob(W + \"/proj/acc_r\" + p + \"[0-9]*.json\")) if os.path.getsize(f) > 0]", globals())'
check "the status line is a status bar a screen reader can read" "$R"' or (R("a") and any(s.startswith("Claude is working") for s in R("a")))'
check "Claude: a hook while it runs" "$R"' or any("Running the PreToolUse hook (lint)" in s for s in R("a"))'
check "Claude: the hook's last line of output as it runs (roadmap 92)" "$R"' or (any("Running the PreToolUse hook (lint): src/app.c: ok" in s for s in R("a")) and any("Running the PreToolUse hook (lint): src/net.c: 2 warnings" in s for s in R("a")))'
check "then the step, with its seconds so far" "$R"' or any(re.search(r"is working\u2026 \d+s   \u00b7   Running Bash npm run build: \d+ s so far", s) for s in R("a"))'
check "Codex: a hook while it runs" "$R"' or any("Running the preToolUse hook (Checking the command)" in s for s in R("c"))'
check "then the command, with its last line of output as it comes" "$R"' or any("Running Shell npm run build: compiling module" in s for s in R("c"))'
check "done: nothing said" 'read(W + "/proj/acc_rdone.json") and "Running" not in json.loads(read(W + "/proj/acc_rdone.json"))["status"]["name"]'
