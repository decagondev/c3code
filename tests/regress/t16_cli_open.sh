# "c3code <folder>": opens a thread there; a second "c3code <folder>" hands the folder to the running c3code and exits.
mkdir -p "$W/cliproj" "$W/cliproj2"
fresh <<J
{"current":"t1","tabs":["t1"],"threads":[{"uid":"t1","title":"T","folder":"C:\\\\proj","mode":0,"provider":0,"session":"","model":"","has_messages":true,"created":$(now),"updated":$(now)}]}
J
C3ARGS='C:\cliproj' launch
(cd "$W/proj" && timeout 30 wine 'C:\c3\c3code.exe' 'C:\cliproj2' </dev/null >/dev/null 2>&1); handoff=$?
sleep 2
finish
check "the folder on the command line got a thread" 'any(t["folder"].lower().rstrip("\\\\").endswith("cliproj") for t in j["threads"])'
check "the second c3code handed its folder over" 'any(t["folder"].lower().endswith("cliproj2") for t in j["threads"])'
check "and exited" "$handoff == 0"
