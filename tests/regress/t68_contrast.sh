# High contrast: with it on, c3code draws in Windows' own system colours, its text at least 4.5:1 against the
# background (WCAG AA); and it still works.
fresh <<J
{"current":"t1","tabs":["t1"],"settings":{"contrast":1},"threads":[{"uid":"t1","title":"T","folder":"C:\\\\proj","mode":0,"provider":0,"session":"","model":"","has_messages":true,"created":$(now),"updated":$(now)}]}
J
python3 -c "
import json
t='Here:\n\n\`\`\`js\nconst port = Number(process.env.PORT) || 3000;\n\`\`\`\n'
L=[{'c3':'user','text':'show me'},{'type':'assistant','message':{'content':[{'type':'text','text':t}]}},{'type':'result','subtype':'success'}]
open('$APP/threads/t1.jsonl','w').write(''.join(json.dumps(x)+'\n' for x in L))"
launch
sleep 3
shot t68
composer "hello"; sleep 6
finish
px() { convert /tmp/c3regress/t68.png -format "%[pixel:p{$1,$2}]" info: 2>/dev/null; }
BG=$(px 1000 300); SIDE=$(px 60 700)
HDR=$(convert /tmp/c3regress/t68.png -crop 46x18+292+152 -format "%[fx:minima.intensity]" info: 2>/dev/null)
echo "transcript=$BG sidebar=$SIDE header-darkest=$HDR"
check "the transcript is in Windows' window colour, not the dark grey" "'$BG' != 'srgb(24,25,28)' and '$BG' != ''"
check "the sidebar too: not c3code's dark chrome" "'$SIDE' != 'srgb(19,20,23)' and '$SIDE' != ''"
check "the speakers' names stand out: at least 4.5:1 (WCAG AA)" "'$HDR' != '' and (1.05 / (float('$HDR' or 1) ** 2.2 + 0.05)) >= 4.5"
check "and it still works: the message went" 'any(e.get("c3")=="user" and e.get("text")=="hello" for e in log("t1"))'
