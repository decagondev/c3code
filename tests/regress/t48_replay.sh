# Replay a turn: its steps (read, edit, command) in a window, step by step.
fresh <<J
{"current":"t1","tabs":["t1"],"threads":[{"uid":"t1","title":"T","folder":"C:\\\\proj","mode":0,"provider":0,"session":"","model":"","has_messages":true,"created":$(now),"updated":$(now)}]}
J
python3 -c "
import json
L=[{'c3':'user','text':'make the port configurable'},
 {'type':'assistant','message':{'content':[{'type':'tool_use','id':'a','name':'Read','input':{'file_path':'C:\\\\proj\\\\src\\\\app.js'}}]}},
 {'type':'user','message':{'content':[{'type':'tool_result','tool_use_id':'a','content':'const port = 3000;'}]}},
 {'type':'assistant','message':{'content':[{'type':'tool_use','id':'b','name':'Edit','input':{'file_path':'C:\\\\proj\\\\src\\\\app.js','old_string':'const port = 3000;','new_string':'const port = Number(process.env.PORT) || 3000;'}}]}},
 {'type':'user','message':{'content':[{'type':'tool_result','tool_use_id':'b','content':'The file was updated.'}]}},
 {'type':'assistant','message':{'content':[{'type':'tool_use','id':'c','name':'Bash','input':{'command':'npm test'}}]}},
 {'type':'user','message':{'content':[{'type':'tool_result','tool_use_id':'c','content':'1 passing'}]}},
 {'type':'assistant','message':{'content':[{'type':'text','text':'Done.'}]}},{'type':'result','subtype':'success','duration_ms':900}]
open('$APP/threads/t1.jsonl','w').write(''.join(json.dumps(x)+'\n' for x in L))"
launch
palette "replay the last turn"
replay=""
for i in $(seq 1 20); do   # wait for the window (up to 10 s): a fixed pause failed now and then when the machine was busy
    replay=$(xdotool search --name "Replay.*3 steps" 2>/dev/null | head -1)
    [ -n "$replay" ] && break
    sleep 0.5
done
key Right; key Right; sleep 1
shot t48_replay
finish
check "the replay window shows the turn's three steps" "'$replay' != ''"
