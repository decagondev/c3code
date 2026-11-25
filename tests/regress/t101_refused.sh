# What was refused or switched, said (roadmap 43a): a step auto mode refused, in the thread with why, and failed in the
# turn's trace; a change of model; Claude Code's warning; and a session that couldn't be saved, which can't be resumed,
# in everything that needs you.
fresh <<J
{"current":"a1","tabs":["a1"],"threads":[
 {"uid":"a1","title":"Alpha task","folder":"C:\\\\proj","mode":4,"provider":0,"session":"","model":"","created":$(now),"updated":$(now)}]}
J
rm -f "$W"/proj/acc_r*.json
probe() { (cd "$W/proj" && wine 'C:\c3\acc_probe.exe' "$@" </dev/null >/dev/null 2>&1); sleep 0.3; }
launch FAKE_REFUSED=lost FAKE_STEPS=1
sleep 3
composer "tidy the shared folder"; sleep 5
key ctrl+shift+a; sleep 1.5
probe 'C:\proj\acc_r1.json'
shot t101_refused
key Escape; sleep 0.5
finish
A='exec("def A(n): return json.loads(read(W + \"/proj/acc_r\" + str(n) + \".json\"))", globals())'
TR="import glob; L=[json.loads(l) for f in sorted(glob.glob(APP+'/traces/*.jsonl')) for l in open(f) if l.strip()]; S=lambda r: r['resourceSpans'][0]['scopeSpans'][0]['spans']"
check "a step auto mode refused: in the thread, with why" 'any(e.get("c3") == "error" and e.get("text","") == "Auto mode didn\x27t allow Bash: It deletes a folder outside the project." for e in log("a1"))'
check "and failed in the turn's trace" 'exec("'"$TR"'", globals()) or any(s["name"] == "execute_tool Bash" and s["status"].get("code") == 2 for x in L for s in S(x))'
check "a change of model, said" 'any(e.get("c3") == "info" and e.get("text","") == "Claude switched from claude-opus-5-5 to claude-sonnet-5-5 after the model declined a request." for e in log("a1"))'
check "Claude Code's warning, said as one" 'any(e.get("text","") == "Claude warns: Effort lowered to high: your admin caps it." for e in log("a1"))'
check "a session that can't be saved: said, and in everything that needs you" "$A"' or (any(e.get("c3") == "error" and "so it can\x27t be resumed later" in e.get("text","") for e in log("a1")) and "can\x27t be resumed" in json.dumps(A(1)["C3Inbox/list"]))'
