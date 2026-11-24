# Ticket triage: three pasted tickets, the agent's reply (a canned one) parsed into three results.
cat > "$W/proj/triage.txt" <<'T'
Here is the triage.
```jsonl
{"id":"T1","title":"Login fails","type":"bug","priority":"P1","area":"auth","effort":"S","duplicate_of":null,"next":"Validate the field"}
{"id":"T2","title":"Dark mode","type":"feature","priority":"P3","area":"ui","effort":"M","duplicate_of":null,"next":"Pick tokens"}
{"id":3,"title":"Crash on PORT","type":"bug","priority":"P0","area":"server","effort":"S","duplicate_of":null,"next":"Parse PORT"}
```
T
fresh <<J
{"current":"t1","tabs":["t1"],"threads":[{"uid":"t1","title":"T","folder":"C:\\\\proj","mode":0,"provider":0,"session":"","model":"","has_messages":true,"created":$(now),"updated":$(now)}]}
J
launch FAKE_REPLY_FILE=triage.txt
palette "triage tickets"; sleep 3.5
click 638 183; typ "regress triage"
click 633 300; typ "Login fails"; key Return; typ "Dark mode"; key Return; typ "Crash on PORT"
click 900 573
sleep 14
finish
check "all three tickets were triaged" 'any("Triaged 3 of 3" in e.get("text","") for t in j["threads"] for e in log(t["uid"]))'
check "the triage thread ran read-only" 'thread(lambda t: t["title"].startswith("Triage"))["mode"] == 2'
