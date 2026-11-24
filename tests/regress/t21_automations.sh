# Scheduled automations: two are due at start-up; the quiet one archives itself, the other waits in "Needs you".
mkdir -p "$W/proj2"
printf 'NOTHING_TO_REPORT\n' > "$W/proj/quiet.txt"; rm -f "$W/proj2/quiet.txt"
fresh <<J
{"current":"t1","tabs":["t1"],"settings":{"automation_runs":{"Quiet check":$(( $(now) - 10800 )),"Daily report":$(( $(now) - 10800 ))}},
 "threads":[{"uid":"t1","title":"T","folder":"C:\\\\proj","mode":0,"provider":0,"session":"","model":"","has_messages":true,"created":$(now),"updated":$(now)}]}
J
cat > "$APP/automations.md" <<'A'
# automations

## Quiet check
folder: C:\proj
agent: claude
schedule: every 2h
---
Check whether anything is broken.

## Daily report
folder: C:\proj2
agent: claude
schedule: every 2h
---
Summarise the project.
A
launch FAKE_REPLY_FILE=quiet.txt
sleep 22
finish
check "the quiet automation ran and archived itself" 'any(t["title"].startswith("\u23f0 Quiet check") and t.get("archived") for t in j["threads"])'
check "the report is waiting for a look" 'any(t["title"].startswith("\u23f0 Daily report") and not t.get("archived") and any("worth a look" in e.get("text","") for e in log(t["uid"])) for t in j["threads"])'
check "both last-run times moved on" 'all(j["settings"]["automation_runs"][k] > time.time() - 120 for k in ("Quiet check", "Daily report"))'
