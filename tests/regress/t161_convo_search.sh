# Search inside conversations (roadmap 124: work/convo_search): the sidebar's filter, with three or more characters,
# finds the words in every thread's conversation with case folded; a screen reader hears, for each thread that says
# it, how many times and the snippet around the first (the list shows the same); a thread that doesn't is left out.
fresh <<J
{"current":"a1","tabs":["a1","b1","c1"],"threads":[
 {"uid":"a1","title":"Alpha task","folder":"C:\\\\proj","mode":0,"provider":0,"session":"","model":"","has_messages":true,"created":$(now),"updated":$(now)},
 {"uid":"b1","title":"Beta task","folder":"C:\\\\proj","mode":0,"provider":0,"session":"","model":"","has_messages":true,"created":$(( $(now) - 60 )),"updated":$(( $(now) - 60 ))},
 {"uid":"c1","title":"Gamma task","folder":"C:\\\\proj","mode":0,"provider":1,"session":"","model":"","has_messages":true,"created":$(( $(now) - 120 )),"updated":$(( $(now) - 120 ))}]}
J
python3 -c "
import json
def w(u,L): open('$APP/threads/'+u+'.jsonl','w').write(''.join(json.dumps(x)+'\n' for x in L))
w('a1',[{'c3':'user','text':'where is the ZEBRA-QUOKKA setting read?'},{'type':'assistant','message':{'content':[{'type':'text','text':'The Zebra-Quokka setting is read in src/app.js.'}]}}])
w('b1',[{'c3':'user','text':'make the port configurable'}])
w('c1',[{'c3':'user','text':'and the zebra-quokka one too'}])"
rm -f "$W"/proj/acc_sr*.json
probe() { (cd "$W/proj" && wine 'C:\c3\acc_probe.exe' "$@" </dev/null >/dev/null 2>&1); sleep 0.3; }
launch
sleep 3
key ctrl+p; sleep 0.5; typ "zebra-quokka"; sleep 3
probe 'C:\proj\acc_sr1.json'
shot t161_convo_search
key Escape; sleep 0.5
finish
A='exec("def D(name): return [i[\"desc\"] for i in json.loads(read(W + \"/proj/acc_sr1.json\"))[\"sidebar\"][\"items\"] if i[\"name\"] == name]", globals())'
check "a thread that says it twice (as typed in any case): how often, and the snippet around the first" "$A"' or any("matches your filter: said 2 times, first: where is the ZEBRA-QUOKKA setting read?" in d for d in D("Alpha task"))'
check "another that says it once" "$A"' or any("said 1 time, first: and the zebra-quokka one too" in d for d in D("Gamma task"))'
check "one that doesn't: left out" "$A"' or not any("matches your filter" in d for d in D("Beta task"))'
