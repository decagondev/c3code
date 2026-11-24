# Loops and batches survive a restart: a running Ralph loop is saved, comes back paused, and resumes; a saved task batch
# comes back held until it's resumed.
fresh <<J
{"current":"t1","tabs":["t1"],"threads":[{"uid":"t1","title":"T","folder":"C:\\\\proj","mode":0,"provider":0,"session":"","model":"","has_messages":true,"created":$(now),"updated":$(now)}]}
J
rm -f "$W/proj/PROMPT.md" "$W/proj/fix_plan.md" "$W/proj/fake_turns.txt"
launch FAKE_DONE_AFTER=99
palette "ralph"; sleep 3.5
click 638 183; typ "restart loop"
click 633 300; typ "Keep improving the docs."
click 900 573
sleep 22
finish
check "the running loop was saved" 'any(l.get("name") == "restart loop" and l.get("iter", 0) >= 1 for l in j["settings"].get("loops", []))'
python3 - "$APP/index.json" <<'P'
import json, sys, time
p = sys.argv[1]; j = json.load(open(p))
j["settings"]["batch"] = {"folder": "C:\\proj", "provider": 0, "parallel": 1, "worktrees": False,
    "tasks": [{"text": "batch task one", "state": 0, "thread": ""}, {"text": "batch task two", "state": 0, "thread": ""}]}
json.dump(j, open(p, "w"))
P
BEFORE=$(python3 -c "import json; print([l['iter'] for l in json.load(open('$APP/index.json'))['settings']['loops'] if l['name']=='restart loop'][0])")
launch FAKE_DONE_AFTER=99
sleep 3
check "it came back paused, saying why (in the loop's thread)" 'any("paused: c3code was restarted" in e.get("text","") for t in j["threads"] if t["title"].startswith("Ralph") for e in log(t["uid"]))'
palette "resume the loops"; sleep 15   # every loop the restart paused
palette "resume the task batch"; sleep 8
finish
check "resumed, it ran more iterations" '[l["iter"] for l in j["settings"]["loops"] if l["name"] == "restart loop"][0] > '"$BEFORE"
check "the batch came back held, then ran when resumed" 'any(t["title"].startswith("batch task") for t in j["threads"])'
check "a paused or running loop is saved again" 'any(l.get("name") == "restart loop" for l in j["settings"].get("loops", []))'
