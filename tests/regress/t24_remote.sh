# Remote access: the page and the API on 127.0.0.1, behind the access token: list, send, approve.
rm -f "$W/proj/fake_claude_msgs.txt" "$W/proj/fake_codex_log.txt"
fresh <<J
{"current":"t1","tabs":["t1","c1"],"settings":{"remote_on":true,"remote_lan":false,"remote_port":8765,"remote_token":"testtoken1234"},
 "threads":[{"uid":"t1","title":"Claude one","folder":"C:\\\\proj","mode":0,"provider":0,"session":"","model":"","has_messages":true,"created":$(now),"updated":$(now)},
            {"uid":"c1","title":"Codex one","folder":"C:\\\\proj","mode":3,"provider":1,"session":"","model":"","has_messages":true,"created":$(now),"updated":$(now)}]}
J
launch
sleep 2
U=http://127.0.0.1:8765; H="Authorization: Bearer testtoken1234"
NOTOK=$(curl -s -o /dev/null -w "%{http_code}" $U/api/threads)
PAGE_NO=$(curl -s -o /dev/null -w "%{http_code}" "$U/")
curl -s "$U/?t=testtoken1234" > /tmp/c3r_page.html   # replies go to files: agent text is never pasted into a check
LIST=$(curl -s -H "$H" $U/api/threads)
CID=$(python3 -c "import json,sys; print([t['id'] for t in json.loads(sys.argv[1]) if t['title']=='Claude one'][0])" "$LIST" 2>/dev/null)
XID=$(python3 -c "import json,sys; print([t['id'] for t in json.loads(sys.argv[1]) if t['title']=='Codex one'][0])" "$LIST" 2>/dev/null)
curl -s -H "$H" -d "{\"id\":$CID,\"text\":\"hello from my phone\"}" $U/api/send >/dev/null
curl -s -H "$H" -d "{\"id\":$XID,\"text\":\"do the task\"}" $U/api/send >/dev/null
sleep 5
curl -s -H "$H" "$U/api/thread?id=$XID" > /tmp/c3r_appr.json
curl -s -H "$H" -d "{\"id\":$XID,\"choice\":0}" $U/api/approve >/dev/null
sleep 4
finish
check "no token: refused" "'$NOTOK' == '401' and '$PAGE_NO' == '401'"
check "the page, with the token" '"<title>c3code</title>" in read("/tmp/c3r_page.html")[:600]'
check "both threads listed" "'$CID'.isdigit() and '$XID'.isdigit()"
check "a message sent from the page reached Claude" '"hello from my phone" in read(W + "/proj/fake_claude_msgs.txt")'
check "the Codex approval showed on the page" '"approval" in json.loads(read("/tmp/c3r_appr.json"))'
check "and approving it there reached Codex" '"\"decision\":\"accept\"" in read(W + "/proj/fake_codex_log.txt")'
