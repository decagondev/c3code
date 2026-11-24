# Linear: connect (the key is stored sealed), start a thread from an issue (In Progress), import issues to the board,
# and mark it Done with a summary. Against a stand-in Linear (tests/fake_linear.py), through the app's WinHTTP client.
LOGF=/tmp/c3_t43_linear_log.txt; rm -f "$LOGF" "$W/proj/fake_claude_msgs.txt"
python3 "$ROOT/tests/fake_linear.py" 38872 "$LOGF" lin_api_testkey > /dev/null 2>&1 &
LPID=$!; sleep 0.8
fresh <<J
{"current":"t1","tabs":["t1"],"settings":{"linear_url":"http://127.0.0.1:38872/graphql"},"threads":[{"uid":"t1","title":"T","folder":"C:\\\\proj","mode":0,"provider":0,"session":"","model":"","has_messages":true,"created":$(now),"updated":$(now)}]}
J
launch
sleep 3; palette "connect linear"; sleep 1.5
typ "lin_api_testkey"; key Return; sleep 4
palette "work on a linear issue"; sleep 1.5
typ "eng-42"; key Return; sleep 10
palette "import linear issues"; sleep 1.5; key Return; sleep 4
palette "mark eng-42 done"; sleep 6
finish
kill $LPID 2>/dev/null
check "the key is stored sealed, never in plain text" '"linear_key" in j["settings"] and "lin_api_testkey" not in read(APP + "/index.json")'
check "a thread started from ENG-42, with its description and comments" 'any(t["title"].startswith("ENG-42: Validate the PORT setting") and any(e.get("c3")=="user" and "Seen in production" in e.get("text","") for e in log(t["uid"])) for t in j["threads"])'
check "Linear: In Progress, then Done with a summary" '"\"state\": \"In Progress\"" in read("'"$LOGF"'") and "\"state\": \"Done\"" in read("'"$LOGF"'") and "Done in c3code" in read("'"$LOGF"'")'
check "the import put ENG-43 on the board (not ENG-42, which has a thread)" '[b.get("linear") for b in j["settings"].get("backlog", [])] == ["ENG-43"]'
