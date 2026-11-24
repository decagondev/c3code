# What's in the agent's context: its instruction files and their size, the conversation since the last compaction
# (what was said; what its tools returned), and what c3code can't see.
source ./repo.sh
if ! make_repo; then echo "  skip  (no Git for Windows)"; return 0; fi
python3 -c "open('$W/rtest/CLAUDE.md','w').write('# Rules\n' + 'Use tabs. ' * 399)"
fresh <<J
{"current":"r1","tabs":["r1"],"threads":[{"uid":"r1","title":"R","folder":"C:\\\\rtest","mode":0,"provider":0,"session":"","model":"","has_messages":true,"created":$(now),"updated":$(now)}]}
J
python3 -c "
import json
big='x' * 3000   # bigger than what came after the compaction: enough to tell (a message of 40k+ characters freezes the UI: being fixed separately)
L=[{'c3':'user','text':'old request ' + big},
 {'type':'assistant','message':{'content':[{'type':'text','text':'old reply ' + big}]}},
 {'type':'system','subtype':'compact_boundary'},
 {'c3':'user','text':'make the port configurable'},
 {'type':'assistant','message':{'content':[{'type':'text','text':'Reading it.'},{'type':'tool_use','id':'a','name':'Read','input':{'file_path':'C:\\\\\\\\rtest\\\\\\\\app.js'}}]}},
 {'type':'user','message':{'content':[{'type':'tool_result','tool_use_id':'a','content':'y' * 8000}]}},
 {'type':'result','subtype':'success'}]
open('$APP/threads/r1.jsonl','w').write(''.join(json.dumps(x)+'\n' for x in L))"
launch
palette "whats in the agent"; sleep 3   # its own first words: nothing else starts that way
finish
check "its instruction file, and how big" 'any(e.get("c3")=="context" and "CLAUDE.md: about 1.0k tokens" in e["text"] for e in log("r1"))'
check "the conversation since the last compaction only (not the 1.5k before it)" 'any(e.get("c3")=="context" and "since the last compaction): about 10 tokens" in e["text"] and "1.5k" not in e["text"] for e in log("r1"))'
check "what its tools returned, on its own line" 'any(e.get("c3")=="context" and "What its tools returned (files it read, command output): about 2.0k tokens" in e["text"] for e in log("r1"))'
check "and what it can't know, said plainly" 'any(e.get("c3")=="context" and "hasn" in e["text"] and "reported" in e["text"] for e in log("r1"))'
