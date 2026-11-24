# Updates: a newer release from the source shows a chip; "Update now" downloads it, checks its SHA-256, swaps it in and
# restarts; the new c3code clears the old file.
LOGF=/tmp/c3_t58_upd.txt; rm -f "$LOGF"
pkill -f "fake_update.py 38875" 2>/dev/null; sleep 0.3
cp "$BIN/c3code.exe" /tmp/c3_t58_served.exe
python3 "$ROOT/tests/fake_update.py" 38875 "$LOGF" /tmp/c3_t58_served.exe > /dev/null 2>&1 & UPDPID=$!
sleep 1
rm -f "$BIN/c3code.old.exe" "$BIN/c3code.new.exe"
fresh <<J
{"current":"t1","tabs":["t1"],"settings":{"update_source":"http://127.0.0.1:38875/latest","update_last":$(now)},
 "threads":[{"uid":"t1","title":"T","folder":"C:\\\\proj","mode":0,"provider":0,"session":"","model":"","has_messages":true,"created":$(now),"updated":$(now)}]}
J
launch
palette "check for updates"; sleep 4
click 460 670; sleep 1
key Down; key Return; sleep 12
again=$(xdotool search --name "c3code" 2>/dev/null | head -1)
finish
kill $UPDPID 2>/dev/null
[ -f "$BIN/c3code.old.exe" ] && OLD=yes || OLD=no
cmp -s "$BIN/c3code.exe" /tmp/c3_t58_served.exe && SAME=yes || SAME=no
check "it asked the source, then downloaded the program" '"/latest c3code" in read("/tmp/c3_t58_upd.txt") and "/c3code.exe" in read("/tmp/c3_t58_upd.txt")'
check "c3code restarted, and cleared the old version" "'$again' != '' and '$OLD' == 'no'"
check "the program in place is the release's" "'$SAME' == 'yes'"
