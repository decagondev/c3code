# Fast, chosen for a thread (roadmap 89a): "Turn on Fast" in Ctrl+K. Claude Code takes it only as a session starts
# ("fastMode":true in its one --settings), so its session resumes with it on the next message; it says it's on (said,
# and the result line says it ran fast), or why it isn't. Codex's next turn asks for its fast tier (serviceTier), said
# in Codex's words; a model that's fast by itself is said, and Fast can turn it off. Kept with the thread.
fresh <<J
{"current":"a1","tabs":["a1","c1"],"threads":[
 {"uid":"a1","title":"Alpha task","folder":"C:\\\\proj","mode":0,"provider":0,"session":"","model":"","created":$(now),"updated":$(now)},
 {"uid":"c1","title":"Codex task","folder":"C:\\\\proj","mode":1,"provider":1,"session":"","model":"","created":$(now),"updated":$(now)}]}
J
rm -f "$W/proj/fake_claude_args.txt" "$W/proj/fake_codex_log.txt"
launch FAKE_STEPS=1
sleep 3
composer "hello"; sleep 8
palette "turn on fast"; sleep 3
composer "more"; sleep 9
shot t147_fast_on
cp "$APP/index.json" "$W/proj/index1.json"
finish
launch FAKE_STEPS=1 FAKE_FAST_REASON=extra_usage_disabled FAKE_CODEX_TIER=priority
sleep 3
composer "again"; sleep 9
key ctrl+Tab; sleep 2
composer "hello codex"
for i in $(seq 1 40); do   # (the stand-in Codex's first turn asks two approvals: Alt+A while one waits, until it's done)
  L="$APP/threads/c1.jsonl"; grep -q '"c3":"done"' "$L" 2>/dev/null && break
  a=$(grep -c 'Waiting for approval' "$L" 2>/dev/null); b=$(grep -c '"text":"Approved"' "$L" 2>/dev/null)
  [ "${a:-0}" -gt "${b:-0}" ] && key alt+a
  sleep 1
done
sleep 1
palette "turn off fast"; sleep 2
composer "slower"; sleep 6
palette "turn on fast"; sleep 2
composer "faster"; sleep 6
shot t147_codex_fast
finish
T='exec("def T(f): return next(t for t in json.load(open(W + \"/proj/\" + f))[\"threads\"] if t[\"uid\"] == \"a1\")\ndef I(u): return [e.get(\"text\",\"\") for e in log(u) if e.get(\"c3\") == \"info\"]\ndef A(): return read(W + \"/proj/fake_claude_args.txt\").splitlines()\ndef X(): return [l for l in read(W + \"/proj/fake_codex_log.txt\").splitlines() if l.startswith(\"<< \") and \"\\\"turn/start\\\"\" in l]", globals())'
check "Claude Code: chosen, said; its session resumes with it, in one --settings" "$T"' or (any(x == "Fast is on for this thread. Claude Code\x27s session resumes with it on your next message." for x in I("a1")) and "fastMode" not in A()[0] and "fastMode" in A()[1] and A()[1].count("--settings") == 1 and "--resume" in A()[1])'
check "Claude Code: it says it's on, said; the turn ran fast; kept with the thread" "$T"' or (any(x == "Fast is on: Claude Code runs in fast mode." for x in I("a1")) and any(e.get("type") == "result" and e.get("usage", {}).get("speed") == "fast" for e in log("a1")) and T("index1.json").get("fast") == 1)'
check "Claude Code: why it isn't on, in plain words" "$T"' or (any(x == "Fast isn\x27t on: it needs usage credits on your account. Claude Code runs at standard speed." for x in I("a1")) and "fastMode" in A()[-1])'
check "Codex: fast by itself, said; Fast turns it off (the next turn asks for the default tier)" "$T"' or (any(x.startswith("Codex runs this model at its fast tier by itself") for x in I("c1")) and any(x == "Fast is off for this thread: Codex runs at standard speed from your next message." for x in I("c1")) and "serviceTier" not in X()[0] and "\"serviceTier\":\"default\"" in X()[1])'
check "Codex: the next turn asks for its fast tier, said in its words" "$T"' or (any(x == "Fast is on for this thread, from your next message: 1.5x speed, increased usage." for x in I("c1")) and "\"serviceTier\":\"priority\"" in X()[2])'
check "Codex: it says it runs fast, said; kept with the thread" "$T"' or (any(x == "Fast is on: Codex runs at its fast tier (1.5x speed, increased usage)." for x in I("c1")) and next(t for t in j["threads"] if t["uid"] == "c1").get("fast") == 1)'
