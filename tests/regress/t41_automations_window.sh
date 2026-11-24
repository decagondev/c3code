# The automations window: each automation with its schedule and next run; Enter runs the selected one, and its run
# goes into the history (with what came of it).
fresh <<J
{"current":"t1","tabs":["t1"],"threads":[{"uid":"t1","title":"T","folder":"C:\\\\proj","mode":0,"provider":0,"session":"","model":"","has_messages":true,"created":$(now),"updated":$(now)}]}
J
cat > "$APP/automations.md" <<'A'
## Nightly look
folder: C:\proj
agent: claude
schedule: daily 23:00
enabled: yes
---
Look over the project. If nothing needs attention, end with NOTHING_TO_REPORT.
A
launch
sleep 3; palette "automations"; sleep 2
shot t41_window
key Return; sleep 12
finish
check "its run is in the history, started and finished" '[r["result"] for r in j["settings"].get("auto_history", {}).get("Nightly look", [])][:1] == ["started"] and len(j["settings"]["auto_history"]["Nightly look"]) == 2'
check "with what came of it" 'j["settings"]["auto_history"]["Nightly look"][-1]["result"] in ("reported", "nothing to report")'
