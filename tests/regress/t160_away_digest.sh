# While you were away (roadmap 123: the digest from work/away_digest): "What happened while I was away" in the palette
# says, since then (here, the last eight hours), by thread: what went wrong (a failed command's last line) and what
# finished (its turns, the changes said, what it cost); a thread not touched since then, and what's older, left out.
fresh <<J
{"current":"a1","tabs":["a1","a2","a3"],"threads":[
 {"uid":"a1","title":"Alpha task","folder":"C:\\\\proj","mode":0,"provider":0,"session":"","model":"","has_messages":true,"cost":0.42,"created":$(now),"updated":$(now)},
 {"uid":"a2","title":"Beta tests","folder":"C:\\\\proj","mode":0,"provider":1,"session":"","model":"","has_messages":true,"created":$(now),"updated":$(now)},
 {"uid":"a3","title":"Gamma old","folder":"C:\\\\proj","mode":0,"provider":0,"session":"","model":"","has_messages":true,"created":$(( $(now) - 90000 )),"updated":$(( $(now) - 90000 ))}]}
J
python3 -c "
import json,time
n=int(time.time()); old=n-40000
def w(u,L): open('$APP/threads/'+u+'.jsonl','w').write(''.join(json.dumps(x,separators=(',',':'))+'\n' for x in L))   # (compact, as c3code writes them)
w('a1',[{'c3':'done','c3ts':old},{'c3':'user','text':'make the port configurable','c3ts':n-600},{'c3':'changes','text':'2 files changed, +9 -1','c3ts':n-500},{'c3':'done','c3ts':n-500}])
w('a2',[{'c3':'shell','cmd':'npm test','exit':1,'text':'ok 1\nFAIL port test\n','c3ts':n-300}])
w('a3',[{'c3':'done','c3ts':old}])"
rm -f "$W"/proj/acc_aw*.json
probe() { (cd "$W/proj" && wine 'C:\c3\acc_probe.exe' "$@" </dev/null >/dev/null 2>&1); sleep 0.3; }
launch
sleep 3
palette "what happened while I was away"; sleep 2
probe 'C:\proj\acc_aw1.json'
shot t160_away_digest
key Escape; sleep 1
finish
A='exec("def A(): return json.loads(read(W + \"/proj/acc_aw1.json\")).get(\"C3Report/text/value\", \"\")", globals())'
check "the digest opens, since then" "$A"' or "While you were away (480 min)" in A()'
check "what went wrong: the failed command and its output's last line" "$A"' or "Problems (1)" in A() and "Beta tests" in A() and "npm test" in A() and "failed (exit 1): FAIL port test" in A()'
check "what finished: its turns, the changes said, what it cost" "$A"' or "Done (1)" in A() and "Alpha task (Claude): 1 turn" in A() and "2 files changed, +9 -1" in A() and "$0.42" in A()'
check "what's older, and a thread not touched since, left out" "$A"' or "Gamma old" not in A() and "2 turns" not in A()'
