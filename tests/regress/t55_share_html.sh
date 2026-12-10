# Share a thread as a web page: one HTML file, code coloured, the agent's HTML shown but never run.
fresh <<J
{"current":"t1","tabs":["t1"],"threads":[{"uid":"t1","title":"Port work","folder":"C:\\\\proj","mode":0,"provider":0,"session":"","model":"","has_messages":true,"created":$(now),"updated":$(now)}]}
J
python3 -c "
import json
L=[{'c3':'user','text':'make the port configurable'},
 {'type':'assistant','message':{'content':[{'type':'text','text':'Done. Here is the change:\n\n\`\`\`js\nconst port = Number(process.env.PORT) || 3000;\n\`\`\`\n\nAnd a demo: <script>alert(1)</script>'}]}},
 {'type':'result','subtype':'success','duration_ms':900}]
open('$APP/threads/t1.jsonl','w').write(''.join(json.dumps(x)+'\n' for x in L))"
rm -f "$W/proj/share.html"
launch C3CODE_NO_OPEN=1
palette "share this thread as a web page"; sleep 2.5
key ctrl+a; typ 'C:\proj\share.html'; key Return; sleep 2
finish
check "a web page was written" 'read(W + "/proj/share.html").startswith("<!doctype html>") and "<title>Port work</title>" in read(W + "/proj/share.html")'
check "the conversation is in it, the code coloured" '"make the port configurable" in read(W + "/proj/share.html") and "<span class=\"kw\">const</span>" in read(W + "/proj/share.html")'
check "no scripts: the agent's HTML is shown, not run" '"<script>" not in read(W + "/proj/share.html") and "&lt;script&gt;" in read(W + "/proj/share.html")'
check "the folder's name only, not its path (the export's own header, with it, left out)" '"C:\\proj" not in read(W + "/proj/share.html") and "C:\\\\proj" not in read(W + "/proj/share.html") and "exported" not in read(W + "/proj/share.html") and read(W + "/proj/share.html").count("<h1>") == 1 and "proj" in read(W + "/proj/share.html")'
