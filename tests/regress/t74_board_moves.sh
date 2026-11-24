# Moving cards on the board (work/board_core's rules): a backlog card dragged to Working starts it; a thread's card moves
# from Done to Review with Ctrl+Left; Needs you follows the thread, so the next Ctrl+Left is refused (its stage stays).
fresh <<J
{"current":"t1","tabs":["t1"],"threads":[{"uid":"t1","title":"Older work","folder":"C:\\\\proj","mode":0,"provider":0,"session":"","model":"","has_messages":true,"created":$(now),"updated":$(now)}],
 "settings":{"backlog":[{"text":"write the notes","folder":"C:\\\\proj"}]}}
J
launch
key ctrl+shift+b; sleep 2
click 1135 190
key ctrl+Left; sleep 1
shot t74_review
key ctrl+Left; sleep 1
xdotool mousemove 140 190 mousedown 1 2>/dev/null; sleep 0.3
xdotool mousemove 300 300 2>/dev/null; sleep 0.2; xdotool mousemove 538 300 2>/dev/null; sleep 0.3
xdotool mouseup 1 2>/dev/null; sleep 4
shot t74_after
finish
check "a backlog card dragged to Working started a thread with its task" 'not j["settings"].get("backlog") and any(t.get("has_messages") and t["uid"] != "t1" and "write the notes" in t["title"] for t in j["threads"])'
check "Done to Review with Ctrl+Left; Needs you refused: the stage stays Review" '[t.get("board") for t in j["threads"] if t["uid"] == "t1"] == [2]'
