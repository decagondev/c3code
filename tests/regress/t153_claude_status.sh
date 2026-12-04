# Claude Code's status (roadmap 96): "/status" in the message box of a Claude Code thread asks the session for its own
# /status (get_status) and never sends it as a message; a thread whose session isn't running starts it first. The
# answer is said in the thread with its lines kept: each section's title and its rows. Ctrl+K has it too. One that
# fails is said with why.
fresh <<J
{"current":"a1","tabs":["a1"],"threads":[
 {"uid":"a1","title":"Alpha task","folder":"C:\\\\proj","mode":0,"provider":0,"session":"","model":"","created":$(now),"updated":$(now)}]}
J
launch
sleep 3
composer "/status"; sleep 2.5
shot t153_claude_status
palette "claude code's status"; sleep 2
finish
launch FAKE_STATUS_FAIL=1
sleep 3
composer "/status"; sleep 2.5
finish
S='exec("def S(): return [e for e in log(\"a1\") if e.get(\"c3\") == \"command_output\"]", globals())'
check "its session started; its status said in the thread, sections and rows, its lines kept" "$S"' or S()[0]["text"] == "Claude Code\x27s status\n\nSession  \nVersion: 2.1.336  \nSession ID: sess-status  \nLogin method: Claude Max account  \nProxy: http://proxy.example:3128\n\nEnvironment  \nModel: claude-opus-5-5  \nMCP servers: 1 connected \u00b7 /mcp  \nSettings come from the project and the user."'
check "never sent as a message" 'not any("/status" in json.dumps(e) for e in log("a1"))'
check "from Ctrl+K too" "$S"' or len(S()) == 2 and S()[1]["text"] == S()[0]["text"]'
check "one that fails: said with why" 'any(e.get("c3") == "error" and e.get("text","") == "Claude Code\x27s status wasn\x27t read: Status is unavailable right now" for e in log("a1"))'
