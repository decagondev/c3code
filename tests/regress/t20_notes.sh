# Suggested project notes: a helper proposes a rule; the chip, a pick and Enter put it into AGENTS.md.
cat > "$W/proj/notes.txt" <<'T'
{"rule": "Run npm test before committing."}
T
rm -f "$W/proj/AGENTS.md" "$W/proj/CLAUDE.md"
fresh <<J
{"current":"t1","tabs":["t1"],"threads":[{"uid":"t1","title":"T","folder":"C:\\\\proj","mode":0,"provider":0,"session":"","model":"","has_messages":true,"created":$(now),"updated":$(now)}]}
J
python3 -c "
import json
L=[{'c3':'user','text':'make the port configurable'},{'type':'assistant','message':{'content':[{'type':'text','text':'Done: PORT is read from the environment; npm test passes.'}]}},{'type':'result','subtype':'success','duration_ms':900}]
open('$APP/threads/t1.jsonl','w').write(''.join(json.dumps(x)+'\n' for x in L))"
launch FAKE_REPLY_FILE=notes.txt
sleep 2; palette "suggest project notes"; sleep 10
click 460 670; sleep 1.5
key Down; key Return; sleep 1.5
key Return; sleep 2
finish
check "the rule landed in AGENTS.md" '"Run npm test before committing." in read(W + "/proj/AGENTS.md") + read(W + "/proj/CLAUDE.md")'
check "the helper thread is gone" '[t["uid"] for t in j["threads"]] == ["t1"]'
