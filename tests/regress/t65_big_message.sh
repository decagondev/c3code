# A huge message (a big paste, a long log line) mustn't freeze the window: 100,000 characters in one paragraph and a
# 40,000-character word draw, and the app stays usable.
fresh <<J
{"current":"r1","tabs":["r1"],"threads":[{"uid":"r1","title":"R","folder":"C:\\\\proj","mode":0,"provider":0,"session":"","model":"","has_messages":true,"created":$(now),"updated":$(now)}]}
J
python3 -c "
import json
para = ''.join('word%d ' % i for i in range(16000))[:100000]
L=[{'c3':'user','text':para},{'type':'assistant','message':{'content':[{'type':'text','text':'Here it is: ' + 'x' * 40000}]}},{'type':'result','subtype':'success'}]
open('$APP/threads/r1.jsonl','w').write(''.join(json.dumps(x)+'\n' for x in L))"
launch
sleep 3
shot t65
composer "still with you"; sleep 6
finish
check "the window drew (not frozen)" "os.path.getsize('/tmp/c3regress/t65.png') > 5000"
check "and it still works: a message sent after" 'any(e.get("c3")=="user" and e.get("text")=="still with you" for e in log("r1"))'
check "the log keeps the whole message" 'any(e.get("c3")=="user" and len(e.get("text","")) == 100000 for e in log("r1"))'
