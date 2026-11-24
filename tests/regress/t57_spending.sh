# Spending: the last 30 days by agent and project, from the logs; the CSV has each day, agent and project that cost.
mkdir -p "$W/proj2"
NOW=$(now)
fresh <<J
{"current":"a","tabs":["a"],"threads":[
 {"uid":"a","title":"A","folder":"C:\\\\proj","mode":0,"provider":0,"session":"","model":"","has_messages":true,"created":$NOW,"updated":$NOW},
 {"uid":"b","title":"B","folder":"C:\\\\proj2","mode":0,"provider":1,"session":"","model":"","has_messages":true,"created":$NOW,"updated":$NOW},
 {"uid":"g","title":"G","folder":"C:\\\\proj","mode":0,"provider":2,"session":"","model":"","has_messages":true,"created":$NOW,"updated":$NOW}]}
J
python3 -c "
import json
now=$NOW
def w(uid, events): open('$APP/threads/'+uid+'.jsonl','w').write(''.join(json.dumps(e)+'\n' for e in events))
w('a', [{'type':'result','total_cost_usd':0.30,'usage':{'input_tokens':1000},'c3ts':now},
        {'type':'result','total_cost_usd':5.00,'usage':{'input_tokens':9},'c3ts':now-40*86400}])
w('b', [{'c3':'done','text':'Done','cost':0.20,'tokens':400,'c3ts':now-2*86400}])
w('g', [{'c3':'done','text':'Done','cost':0.10,'tokens':100,'c3ts':now}])"
rm -f "$W/proj/spend.csv"
launch
palette "export spending as csv"; sleep 4
key ctrl+a; typ 'C:\proj\spend.csv'; key Return; sleep 2
shot t57_chart
finish
check "the CSV: three rows (the 40-day-old turn is out)" 'len(read(W + "/proj/spend.csv").strip().splitlines()) == 4'
check "Claude in proj today, Grok in proj today, Codex in proj2 two days ago" 'all(s in read(W + "/proj/spend.csv") for s in (",Claude,\"proj\",0.3000,1000", ",Grok,\"proj\",0.1000,100", ",Codex,\"proj2\",0.2000,400"))'
