# Copying between GitHub, the spec and Linear: each thing once (a second run creates nothing), linked both ways.
LOGF=/tmp/c3_t44_linear_log.txt; rm -f "$LOGF" "$BIN/gh_log.txt"
printf '# Spec\n\n- [x] Read the port\n- [ ] Validate the port number\n- [ ] Log the port on start\n' > "$W/proj/SPEC.md"
python3 "$ROOT/tests/fake_linear.py" 38873 "$LOGF" lin_api_testkey > /dev/null 2>&1 &
LPID=$!; sleep 0.8
fresh <<J
{"current":"t1","tabs":["t1"],"settings":{"linear_url":"http://127.0.0.1:38873/graphql"},"threads":[{"uid":"t1","title":"T","folder":"C:\\\\proj","mode":0,"provider":0,"session":"","model":"","has_messages":true,"created":$(now),"updated":$(now)}]}
J
launch
sleep 3; palette "connect linear"; sleep 1.5; typ "lin_api_testkey"; key Return; sleep 4
for round in 1 2; do
  palette "copy github issues to linear"; sleep 1.5; typ "eng"; key Return; sleep 5
  palette "send the spec"; sleep 1.5; typ "eng"; key Return; sleep 5
done
palette "copy a linear issue to github"; sleep 1.5; typ "ENG-42"; key Return; sleep 5
finish
kill $LPID 2>/dev/null
rm -f "$W/proj/SPEC.md"
check "GitHub's two open issues became two Linear issues (and only once)" 'sum(1 for l in read("'"$LOGF"'").splitlines() if "\"op\": \"create\"" in l and "From GitHub" in l) == 2'
check "the spec's two open items became two Linear issues (and only once)" 'sum(1 for l in read("'"$LOGF"'").splitlines() if "\"op\": \"create\"" in l and "SPEC.md" in l) == 2'
check "ENG-42 became a GitHub issue, linked on the Linear issue" '"issue create --title ENG-42: Validate the PORT setting" in read(W + "/c3/gh_log.txt") and "issues/99" in read("'"$LOGF"'")'
check "the links are kept" 'len(j["settings"].get("issue_links", {})) == 5'
