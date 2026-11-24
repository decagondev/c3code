# Save a thread as a recipe (agent, model, mode, the messages as steps under {{task}}), then run the recipe.
fresh <<J
{"current":"t1","tabs":["t1"],"threads":[{"uid":"t1","title":"Port work","folder":"C:\\\\proj","mode":2,"provider":0,"session":"","model":"","model_sel":"haiku","has_messages":true,"created":$(now),"updated":$(now)}]}
J
python3 -c "
import json
L=[{'c3':'user','text':'make the port configurable'},{'type':'result','subtype':'success'},{'c3':'user','text':'add a test for a bad PORT'},{'type':'result','subtype':'success'}]
open('$APP/threads/t1.jsonl','w').write(''.join(json.dumps(x)+'\n' for x in L))"
rm -f "$APP/recipes.md"
launch
palette "save this thread as a recipe"; sleep 2
key ctrl+a; typ "Port fix"; key Return; sleep 3
editor=$(xdotool search --name "recipes.md" 2>/dev/null | head -1)
key alt+F4; sleep 1   # close the editor (nothing unsaved): the main window has the keys again
palette "recipe port fix"; sleep 2.5
typ "handle IPv6 addresses"; key Return; sleep 8
finish
check "recipes.md got the recipe: agent, model, mode, {{task}}, the steps" 'all(s in read(APP + "/recipes.md") for s in ("## Port fix", "agent: claude", "model: haiku", "mode: read-only", "{{task}}", "1. make the port configurable", "2. add a test for a bad PORT"))'
check "the editor opened on recipes.md" "'$editor' != ''"
check "running it: a read-only Claude thread on haiku with the task and the steps" 'any(t["uid"] != "t1" and t["provider"] == 0 and t["mode"] == 2 and t.get("model_sel") == "haiku" and any(e.get("c3")=="user" and "handle IPv6 addresses" in e.get("text","") and "1. make the port configurable" in e.get("text","") for e in log(t["uid"])) for t in j["threads"])'
