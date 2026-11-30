# Thinking as it goes (roadmap 73a): while the model thinks, the status line says so: Claude Code with about how much
# so far (thinking_tokens), Codex with the heading of its summary as it comes (item/reasoning/summaryTextDelta); it goes
# once it replies or its reasoning is done. Read through the status bar, as a screen reader would.
fresh <<J
{"current":"a1","tabs":["a1","c1"],"threads":[
 {"uid":"a1","title":"Alpha task","folder":"C:\\\\proj","mode":0,"provider":0,"session":"","model":"","created":$(now),"updated":$(now)},
 {"uid":"c1","title":"Codex task","folder":"C:\\\\proj","mode":1,"provider":1,"session":"","model":"","created":$(now),"updated":$(now)}]}
J
rm -f "$W"/proj/acc_k*.json
probe() { (cd "$W/proj" && wine 'C:\c3\acc_probe.exe' "$@" </dev/null >/dev/null 2>&1); }
launch
sleep 3
composer "think hard about it"
for i in $(seq 1 14); do probe "C:\\proj\\acc_ka$i.json"; sleep 0.4; done
shot t131_thinking_claude
sleep 2
probe 'C:\proj\acc_kadone.json'
key ctrl+Tab; sleep 2
composer "think hard about the build"
for i in $(seq 1 14); do probe "C:\\proj\\acc_kc$i.json"; sleep 0.4; done
shot t131_thinking_codex
sleep 4
probe 'C:\proj\acc_kcdone.json'
finish
R='exec("import glob, re\ndef R(p): return [json.loads(open(f).read())[\"status\"][\"name\"] for f in sorted(glob.glob(W + \"/proj/acc_k\" + p + \"[0-9]*.json\")) if os.path.getsize(f) > 0]\ndef D(p): return json.loads(read(W + \"/proj/acc_k\" + p + \"done.json\") or \"{}\").get(\"status\",{}).get(\"name\",\"\")", globals())'
check "Claude: thinking, with about how much so far, as it grows" "$R"' or (any(re.search(r"Thinking, about [0-9],[0-9]{3} tokens so far", s) for s in R("a")) and len(set(re.findall(r"about ([0-9,]+) tokens", " ".join(R("a"))))) >= 2)'
check "Claude: gone once it replies" "$R"' or (D("a") and "Thinking" not in D("a"))'
check "Codex: thinking, with its summary's heading once it has one" "$R"' or any("Thinking: Checking the build script" in s for s in R("c"))'
check "Codex: gone once its reasoning is done" "$R"' or (D("c") and "Thinking" not in D("c"))'
