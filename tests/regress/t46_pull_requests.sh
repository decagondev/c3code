# Others' pull requests: the list, then an agent review (read-only) and an agent addressing the review comments, each in
# a worktree checked out to the PR's branch (gh pr checkout).
source ./repo.sh
if ! make_repo; then echo "  skip  (no Git for Windows)"; return 0; fi
rm -f /tmp/c3_t46_gh.txt
fresh <<J
{"current":"r1","tabs":["r1"],"threads":[{"uid":"r1","title":"R","folder":"C:\\\\rtest","mode":0,"provider":0,"session":"","model":"","has_messages":true,"created":$(now),"updated":$(now)}]}
J
launch FAKE_GH_LOG='Z:\tmp\c3_t46_gh.txt'
sleep 3; palette "review pull requests"; sleep 6
click 338 95; sleep 15
palette "review pull requests"; sleep 6
click 530 95; sleep 15
finish
check "two PR threads, a review and the fixes" 'sorted(t["title"].split(":")[0] for t in j["threads"] if t["title"].startswith("PR #7")) == ["PR #7 fixes", "PR #7 review"]'
check "the review is read-only and asks for findings" 'any(t["title"].startswith("PR #7 review") and t["mode"] == 2 and any(e.get("c3")=="user" and "Review pull request #7" in e.get("text","") for e in log(t["uid"])) for t in j["threads"])'
check "the fixes got every review comment, line comments too" 'any(t["title"].startswith("PR #7 fixes") and any(e.get("c3")=="user" and all(s in e.get("text","") for s in ("Please add a test for a bad PORT", "app.js, line 1", "Number() of a bad value is NaN")) for e in log(t["uid"])) for t in j["threads"])'
check "both checked out the PR branch" 'read("/tmp/c3_t46_gh.txt").count("checkout 7") == 2'
