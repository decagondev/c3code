# Subagents: a Claude turn's Task call shows as a row under the thread, with its steps; a click replays its own steps.
cp subs_stream.txt "$W/proj/subs_stream.txt"
fresh <<J
{"current":"t1","tabs":["t1"],"threads":[{"uid":"t1","title":"T","folder":"C:\\\\proj","mode":0,"provider":0,"session":"","model":"","has_messages":true,"created":$(now),"updated":$(now)}]}
J
launch FAKE_STREAM_FILE=subs_stream.txt FAKE_STREAM_PAUSE=800
composer "where is login?"; sleep 14
shot t51_sidebar
click 150 270; sleep 2.5   # after the turn: no "Working" chip above, so the row sits higher
sub=$(xdotool search --name "subagent: Find the auth code.*2 steps" 2>/dev/null | head -1)
finish
check "the subagent's row opened a replay of its own two steps" "'$sub' != ''"
check "its steps were logged with the subagent's id" 'sum(1 for e in log("t1") if e.get("parent_tool_use_id") == "task1") == 4'
