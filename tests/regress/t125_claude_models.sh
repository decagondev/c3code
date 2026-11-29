# Claude Code's own model list (roadmap 68a): its initialize answer's models are kept (index.json) and the thread's
# model picker lists them, each with its name and what it's for; the effort picker lists only the levels the model
# takes; a thread's model is shown by its name. Until a session has said, the built-in list.
fresh <<J
{"current":"a1","tabs":["a1","a2"],"threads":[
 {"uid":"a1","title":"Alpha task","folder":"C:\\\\proj","mode":0,"provider":0,"session":"","model":"","created":$(now),"updated":$(now)},
 {"uid":"a2","title":"Quick task","folder":"C:\\\\proj","mode":0,"provider":0,"session":"","model":"","model_sel":"haiku","created":$(now),"updated":$(now)}]}
J
rm -f "$W"/proj/acc_m*.json "$W"/proj/menu*.txt
probe() { (cd "$W/proj" && wine 'C:\c3\acc_probe.exe' "$@" </dev/null >/dev/null 2>&1); sleep 0.3; }
launch C3_TEST_MENU_DUMP='C:\proj\menu.txt'
sleep 3
palette "choose model"; sleep 2
cp "$W/proj/menu.txt" "$W/proj/menu0.txt"; probe 'C:\proj\acc_m0.json'                 # (before a session has said: the built-in list)
key Escape; sleep 1
finish
launch C3_TEST_MENU_DUMP='C:\proj\menu.txt' FAKE_STEPS=1 FAKE_MODELS='[{"value":"default","displayName":"Default (recommended)","description":"Opus 5.5 for most work","supportsEffort":true,"supportedEffortLevels":["low","medium","high","xhigh","max"]},{"value":"opus","displayName":"Opus 5.5","description":"Most capable for complex work","supportsEffort":true,"supportedEffortLevels":["low","medium","high","xhigh","max"]},{"value":"fable","displayName":"Fable 5.2","description":"For the hardest problems","supportsEffort":true,"supportedEffortLevels":["high","xhigh","max"]},{"value":"haiku","displayName":"Haiku 5.5","description":"Fastest for quick answers","supportsEffort":false}]'
sleep 3
composer "hello"; sleep 5
palette "choose model"; sleep 2
cp "$W/proj/menu.txt" "$W/proj/menu1.txt"; probe 'C:\proj\acc_m1.json'
shot t125_claude_models
key Escape; sleep 1
finish
launch C3_TEST_MENU_DUMP='C:\proj\menu.txt'
sleep 3
key ctrl+Tab; sleep 2
palette "choose model"; sleep 2
cp "$W/proj/menu.txt" "$W/proj/menu2.txt"; probe 'C:\proj\acc_m2.json'                 # (another launch: the list kept; a model that takes no effort levels)
key Escape; sleep 1
probe 'C:\proj\acc_m3.json'
finish
M='exec("def M(n): return [l.lstrip(\"*\").split(\"\\t\")[0] for l in read(W + \"/proj/menu\" + str(n) + \".txt\").splitlines()]\ndef F(n): return read(W + \"/proj/menu\" + str(n) + \".txt\").splitlines()", globals())'
check "before a session has said: the built-in list" "$M"' or ("Opus 1M" in M(0) and "Sonnet" in M(0))'
check "kept: its models, in index.json" '[m["value"] for m in j.get("claude_models", [])] == ["default", "opus", "fable", "haiku"]'
check "the model picker lists them, each with its name and what it's for" "$M"' or (M(1)[1:6] == ["Default model", "Opus 5.5", "Fable 5.2", "Haiku 5.5", "Custom model id\u2026"] and "Opus 5.5\tMost capable for complex work" in F(1))'
check "the effort picker: the default's levels" "$M"' or all(x in M(1) for x in ("Low", "Max", "Ultra Code"))'
check "kept for the next launch; a model that takes no effort levels: none offered" "$M"' or ("Fable 5.2" in M(2) and M(2)[M(2).index("EFFORT") + 1:] == ["Default effort"])'
check "a thread's model shown by its name" 'any(v.get("name", "") == "Model: Haiku 5.5" for k, v in json.loads(read(W + "/proj/acc_m3.json")).items() if k.startswith("control"))'
