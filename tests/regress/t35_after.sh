# Work that waits for other work: a message queued in one thread goes when another thread's turn ends.
fresh <<J
{"current":"a1","tabs":["a1","b1"],"threads":[
 {"uid":"a1","title":"API work","folder":"C:\\\\proj","mode":0,"provider":0,"session":"","model":"","has_messages":true,"created":$(now),"updated":$(now)},
 {"uid":"b1","title":"Docs work","folder":"C:\\\\proj","mode":0,"provider":0,"session":"","model":"","has_messages":true,"created":$(now),"updated":$(now)}]}
J
launch FAKE_STREAM_MS=1500
sleep 3; composer "build the API"; sleep 1.5
key ctrl+Tab; sleep 1.5
typ "write the docs for it"; sleep 0.5
palette "send this after"; sleep 1.5
sleep 1; typ "API work"; sleep 1; key Return; sleep 3   # the palette lists the threads
QUEUED=$(python3 -c "import json; t=[t for t in json.load(open('$APP/index.json'))['threads'] if t['uid']=='b1'][0]; print(t.get('after',{}).get('msg',''))" 2>/dev/null)
sleep 25
finish
check "while the API turn ran, the docs message waited (and was saved)" '"'"$QUEUED"'" == "write the docs for it" or any("Queued: this message goes when" in e.get("text","") for e in log("b1"))'
check "when it ended, the docs message went" 'any(e.get("c3")=="user" and e.get("text","")=="write the docs for it" for e in log("b1"))'
check "saying why" 'any("finished its turn, so the queued message went" in e.get("text","") for e in log("b1"))'
