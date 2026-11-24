# Explain the last turn's changes: from git, the turn's edits and the agent's words; the riskiest first, nothing invented.
source ./repo.sh
if ! make_repo changed; then echo "  skip  (no Git for Windows)"; return 0; fi
printf 'API_KEY=sk-live-abcdefghijklmnopqrstuvwxyz1234\n' > "$W/rtest/.env"
fresh <<J
{"current":"r1","tabs":["r1"],"threads":[{"uid":"r1","title":"R","folder":"C:\\\\rtest","mode":0,"provider":0,"session":"","model":"","has_messages":true,"created":$(now),"updated":$(now)}]}
J
python3 -c "
import json
L=[{'c3':'user','text':'make the port configurable'},
 {'type':'assistant','message':{'content':[{'type':'text','text':'Looking at the port.'},{'type':'tool_use','id':'a','name':'Edit','input':{'file_path':'C:\\\\\\\\rtest\\\\\\\\app.js','old_string':'3000','new_string':'process.env.PORT || 3000'}}]}},
 {'type':'user','message':{'content':[{'type':'tool_result','tool_use_id':'a','content':'ok'}]}},
 {'type':'assistant','message':{'content':[{'type':'text','text':'I changed app.js to read PORT from the environment, falling back to 3000.'}]}},
 {'type':'result','subtype':'success'}]
open('$APP/threads/r1.jsonl','w').write(''.join(json.dumps(x)+'\n' for x in L))"
launch
palette "explain the last turn"; sleep 6
finish
check "an explanation, riskiest first: the .env (a secret?) before app.js" 'any(e.get("c3")=="explain" and e["text"].find("### .env") >= 0 and e["text"].find("### .env") < e["text"].find("### app.js") for e in log("r1"))'
check "app.js: its edit, and what the agent said about it" 'any(e.get("c3")=="explain" and "1 edit this turn" in e["text"] and "read PORT from the environment" in e["text"] for e in log("r1"))'
check "the agent's summary, in its words" 'any(e.get("c3")=="explain" and "In the agent" in e["text"] and "I changed app.js" in e["text"] for e in log("r1"))'
