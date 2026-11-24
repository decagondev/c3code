# Keys: keys.json moves the palette to Ctrl+E (so Ctrl+K is free) and gives a command its own key; a plain letter and a
# key that's taken are refused.
fresh <<J
{"current":"t1","tabs":["t1"],"threads":[{"uid":"t1","title":"T","folder":"C:\\\\proj","mode":0,"provider":0,"session":"","model":"","has_messages":true,"created":$(now),"updated":$(now)}]}
J
printf '{"c3":"user","text":"hello"}\n{"type":"result","subtype":"success"}\n' > "$APP/threads/t1.jsonl"
printf '{"palette": "Ctrl+E", "command:What'"'"'s in the agent'"'"'s context?": "Ctrl+Shift+Q", "find": "q", "board": "Ctrl+E"}\n' > "$APP/keys.json"
launch
sleep 1
key ctrl+k; sleep 0.8; typ "whats in the agent"; key Return; sleep 2   # Ctrl+K: no longer the palette
key ctrl+a; key Delete; sleep 0.5
key ctrl+e; sleep 0.8; typ "whats in the agent"; key Return; sleep 2   # Ctrl+E: the palette now
key ctrl+shift+q; sleep 2                                              # the command's own key
finish
rm -f "$APP/keys.json"
check "Ctrl+E opened the palette, and Ctrl+Shift+Q ran the command: two reports, not three" 'sum(1 for e in log("t1") if e.get("c3")=="context") == 2'
