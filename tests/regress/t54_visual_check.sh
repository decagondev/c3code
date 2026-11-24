# Visual checks: with a preview running, a turn ends with a screenshot of it (headless Edge); the chip sends it to
# the agent as an image.
rm -f "$W/proj/fake_claude_msgs.txt" /tmp/c3_t54_edge.txt
rm -rf "$APP/shots"
fresh <<J
{"current":"t1","tabs":["t1"],"threads":[{"uid":"t1","title":"T","folder":"C:\\\\proj","mode":0,"provider":0,"session":"","model":"","has_messages":true,"created":$(now),"updated":$(now)}]}
J
launch FAKE_EDGE_LOG='Z:\tmp\c3_t54_edge.txt'
palette "set the dev command"; sleep 2
key ctrl+a; typ 'cmd /c ping -n 200 127.0.0.1'; key Return; sleep 1.5
palette "start the preview"; sleep 4
composer "make the header blue"; sleep 14
click 460 670; sleep 8
finish
check "Edge took the screenshot of the preview's address" '"--screenshot=" in read("/tmp/c3_t54_edge.txt") and "http://localhost:" in read("/tmp/c3_t54_edge.txt")'
check "each turn's screenshot is kept, and noted in the thread" 'os.path.isdir(APP + "/shots") and len(os.listdir(APP + "/shots")) >= 1 and sum(1 for e in log("t1") if "Screenshot of the preview:" in e.get("text","")) == len(os.listdir(APP + "/shots"))'
check "the chip sent it to the agent as an image" '"1 image block(s)" in read(W + "/proj/fake_claude_msgs.txt")'
