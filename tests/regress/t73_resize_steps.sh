# Repaint check: widen the window in small steps (as dragging its edge does); nothing stale may remain.
fresh <<J
{"current":"t1","tabs":["t1"],"threads":[{"uid":"t1","title":"T","folder":"C:\\\\proj","mode":0,"provider":3,"session":"","model":"","has_messages":false,"created":$(now),"updated":$(now)}]}
J
launch
xdotool windowsize $WID 1100 800; sleep 1
for w in $(seq 1110 12 1650); do xdotool windowsize $WID $w 800; sleep 0.05; done
sleep 1; shot steps_end
finish
