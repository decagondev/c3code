# Codex thinking on a local model (roadmap 102): a model that gives its reasoning as text (gpt-oss on Ollama or LM
# Studio), not a summary. While it comes, the status line says Codex is thinking, with no heading; once its reasoning is
# done that goes, and its text is the thread's thought. Read through the status bar, as a screen reader would.
fresh <<J
{"current":"c1","tabs":["c1"],"threads":[{"uid":"c1","title":"Codex task","folder":"C:\\\\proj","mode":1,"provider":1,"session":"","model":"","has_messages":false,"created":$(now),"updated":$(now)}]}
J
rm -f "$W"/proj/acc_kl*.json
probe() { (cd "$W/proj" && wine 'C:\c3\acc_probe.exe' "$@" </dev/null >/dev/null 2>&1); }
launch
sleep 3
composer "think locally about it"
for i in $(seq 1 12); do probe "C:\\proj\\acc_kl$i.json"; sleep 0.4; done
shot t158_local_thinking
sleep 5
probe 'C:\proj\acc_kldone.json'
finish
R='exec("import glob\ndef R(): return [json.loads(open(f).read())[\"status\"][\"name\"] for f in sorted(glob.glob(W + \"/proj/acc_kl[0-9]*.json\")) if os.path.getsize(f) > 0]\ndef D(): return json.loads(read(W + \"/proj/acc_kldone.json\") or \"{}\").get(\"status\",{}).get(\"name\",\"\")\ndef T(): return [e.get(\"text\",\"\") for e in log(\"c1\")]", globals())'
check "thinking, while its reasoning comes as text" "$R"' or any("Thinking" in s for s in R())'
check "no heading made up from it" "$R"' or not any("Thinking:" in s for s in R())'
check "gone once its reasoning is done" "$R"' or (D() and "Thinking" not in D())'
check "its reasoning is the thread's thought" "$R"' or any("Let me look at the files first." in x for x in T())'
