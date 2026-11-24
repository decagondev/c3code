# A preview per thread: the dev command runs in each thread's folder with its own port in PORT.
mkdir -p "$W/proj2"; rm -f "$W/proj/preview_port.txt" "$W/proj2/preview_port.txt"
fresh <<J
{"current":"p1","tabs":["p1","p2"],"settings":{"projects":{"c:\\\\proj":{"dev_command":"echo %PORT%> preview_port.txt"},"c:\\\\proj2":{"dev_command":"echo %PORT%> preview_port.txt"}}},"threads":[
 {"uid":"p1","title":"One","folder":"C:\\\\proj","mode":0,"provider":0,"session":"","model":"","has_messages":true,"created":$(now),"updated":$(now)},
 {"uid":"p2","title":"Two","folder":"C:\\\\proj2","mode":0,"provider":0,"session":"","model":"","has_messages":true,"created":$(now),"updated":$(now)}]}
J
launch
sleep 3; palette "start the preview"; sleep 4
key Escape; key ctrl+Tab; sleep 1.5
palette "start the preview"; sleep 4
finish
check "the first thread's server got port 3100" 'read(W + "/proj/preview_port.txt").strip() == "3100"'
check "the second got its own (3101)" 'read(W + "/proj2/preview_port.txt").strip() == "3101"'
check "with the address in the thread" 'any("http://localhost:3100" in e.get("text","") for e in log("p1"))'
