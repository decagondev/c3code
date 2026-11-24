# Actions from the remote page: the API lists what a thread can start (the next spec item, recipes) and runs one.
printf '# Spec\n\n- [x] Read the port\n- [ ] Validate the port number\n' > "$W/proj/SPEC.md"
rm -f "$W/proj/fake_claude_msgs.txt"
fresh <<J
{"current":"t1","tabs":["t1"],"settings":{"remote_on":true,"remote_lan":false,"remote_port":8766,"remote_token":"acttoken99"},"threads":[{"uid":"t1","title":"T","folder":"C:\\\\proj","mode":0,"provider":0,"session":"","model":"","has_messages":true,"created":$(now),"updated":$(now)}]}
J
launch
sleep 4
U=http://127.0.0.1:8766; H="Authorization: Bearer acttoken99"
TID=$(curl -s -H "$H" $U/api/threads | python3 -c "import json,sys; print(json.load(sys.stdin)[0]['id'])")
curl -s -H "$H" "$U/api/actions?id=$TID" > /tmp/c3r_actions.json
curl -s -H "$H" -d "{\"id\":$TID,\"action\":\"spec_next\"}" $U/api/action > /dev/null
sleep 8
finish
rm -f "$W/proj/SPEC.md"
check "the actions list the next spec item and the recipes" 'any(a["id"] == "spec_next" and "Validate the port number" in a["label"] for a in json.loads(read("/tmp/c3r_actions.json"))["actions"]) and any(a["id"].startswith("recipe:") for a in json.loads(read("/tmp/c3r_actions.json"))["actions"])'
check "running one sends the agent the item" '"Validate the port number" in read(W + "/proj/fake_claude_msgs.txt")'
