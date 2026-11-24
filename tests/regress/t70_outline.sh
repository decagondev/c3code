# The outline of a long thread: each request, its result as recorded, the agent's decisions quoted; Ctrl+Shift+O, and
# Ctrl+C copies it as Markdown.
fresh <<J
{"current":"t1","tabs":["t1"],"threads":[{"uid":"t1","title":"Long one","folder":"C:\\\\proj","mode":0,"provider":0,"session":"","model":"","has_messages":true,"created":$(now),"updated":$(now)}]}
J
python3 -c "
import json
L=[{'c3':'user','text':'make the port configurable'},
 {'type':'assistant','message':{'content':[{'type':'text','text':'I will read PORT from the environment instead of hard-coding it.'}]}},
 {'c3':'changes','text':'1 file changed, +1 \u22121'},{'type':'result','subtype':'success'},
 {'c3':'user','text':'deploy it'},{'c3':'error','text':'Agent crashed'},{'type':'result','subtype':'error_during_execution'},
 {'c3':'user','text':'add a health check'},{'type':'assistant','message':{'content':[{'type':'text','text':'Added /health.'}]}},{'type':'result','subtype':'success'}]
open('$APP/threads/t1.jsonl','w').write(''.join(json.dumps(x)+'\n' for x in L))"
launch
sleep 2
key ctrl+shift+o; sleep 2
win=$(xdotool search --name "Outline .* Long one" 2>/dev/null | head -1)
key ctrl+c; sleep 1
xclip -o -selection clipboard 2>/dev/null > /tmp/c3_t70_clip.txt
finish
check "Ctrl+Shift+O opened the outline" "'$win' != ''"
check "every request, in order" '0 <= read("/tmp/c3_t70_clip.txt").find("1. **make the port configurable**") < read("/tmp/c3_t70_clip.txt").find("2. **deploy it**") < read("/tmp/c3_t70_clip.txt").find("3. **add a health check**")'
check "its result as recorded, and the agent's decision in its words" '"1 file changed" in read("/tmp/c3_t70_clip.txt") and "> I will read PORT from the environment instead of hard-coding it." in read("/tmp/c3_t70_clip.txt")'
check "a turn that failed, marked" '"\u2717 Agent crashed" in read("/tmp/c3_t70_clip.txt")'
