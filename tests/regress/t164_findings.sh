# Findings (roadmap 166b): the review gate's reply as findings is kept with the thread, said as a list, and shown in
# Review changes.
source ./repo.sh
if ! make_repo changed; then echo "  skip  (no Git for Windows)"; return 0; fi
printf 'CHANGES\n{"findings":[{"file":"app.js","line":1,"severity":"major","category":"correctness","title":"PORT is not checked","explanation":"It may not be a number."},{"file":"app.js","line":2,"severity":"trivial","category":"maintainability","title":"Name the export"}]}\n' > "$W/rtest/findings.txt"
printf 'findings.txt\n' >> "$W/rtest/.gitignore"
fresh <<J
{"current":"r1","tabs":["r1"],"threads":[{"uid":"r1","title":"R","folder":"C:\\\\rtest","mode":0,"provider":0,"session":"","model":"","has_messages":true,"created":$(now),"updated":$(now)}]}
J
launch FAKE_REPLY_FILE=findings.txt
sleep 3
palette "turn on the review gate"; sleep 1.5
palette "commit"; sleep 3
key ctrl+Return; sleep 20
key Escape; sleep 2
palette "review changes"; sleep 4
shot t164-findings
finish
check "the findings are kept with the thread" '[f["title"] for f in thread(lambda t: t["uid"]=="r1")["findings"]["findings"]] == ["PORT is not checked", "Name the export"]'
check "they are said as a list" 'any("changes requested (2 problems)" in e.get("text","") and "[major, correctness] app.js, line 1" in e.get("text","") for e in log("r1"))'
check "and counted" 'any("Review: 2 findings (1 major, 1 trivial)" in e.get("text","") for e in log("r1"))'

# Picking one shows its file and line, past a wrapped line and far down; the filter and Dismiss
make_repo changed
python3 - "$W/rtest/app.js" <<'PY'
import sys
lines = ["const v%d = %d;" % (i, i) for i in range(1, 61)]
lines[4] = "const long = '" + "word " * 60 + "';"
lines[49] = "const target = process.env.PORT;"
open(sys.argv[1], "w").write("\n".join(lines) + "\n")
PY
printf 'CHANGES\n{"findings":[{"file":"app.js","line":50,"severity":"critical","category":"security","title":"The target line","explanation":"Line fifty."},{"file":"app.js","line":2,"severity":"trivial","title":"A nit"}]}\n' > "$W/rtest/findings.txt"
printf 'findings.txt\n' >> "$W/rtest/.gitignore"
fresh <<J
{"current":"r1","tabs":["r1"],"threads":[{"uid":"r1","title":"R","folder":"C:\\\\rtest","mode":0,"provider":0,"session":"","model":"","has_messages":true,"created":$(now),"updated":$(now)}]}
J
launch FAKE_REPLY_FILE=findings.txt
sleep 3
palette "turn on the review gate"; sleep 1.5
palette "commit"; sleep 3
key ctrl+Return; sleep 20
key Escape; sleep 2
palette "review changes"; sleep 4
click 198 482; sleep 1
shot t164-picked
rm -f "$W/proj/acc_findings.json"; (cd "$W/proj" && wine 'C:\c3\acc_probe.exe' 'C:\proj\acc_findings.json' </dev/null >/dev/null 2>&1)   # what a screen reader reads
click 216 443; sleep 1
shot t164-filtered
click 198 482; sleep 0.5
xdotool mousemove 198 482 click 3 2>/dev/null; sleep 1
key Down Down; key Return; sleep 1
finish
check "a screen reader hears the title, how serious and where" '"The target line" in read(W+"/proj/acc_findings.json") and "critical, security; app.js, line 50; open" in read(W+"/proj/acc_findings.json")'
check "Dismiss is kept" '[f["state"] for f in thread(lambda t: t["uid"]=="r1")["findings"]["findings"]] == ["dismissed", "open"]'

# A cross-agent review's findings go to the thread it reviewed, and are sent back as a list
make_repo changed
printf '{"findings":[{"file":"app.js","line":1,"severity":"major","title":"Cross finding","explanation":"The port is fixed."}]}\n' > "$W/rtest/findings.txt"
printf 'findings.txt\n' >> "$W/rtest/.gitignore"
fresh <<J
{"current":"r1","tabs":["r1"],"threads":[{"uid":"r1","title":"R","folder":"C:\\\\rtest","mode":0,"provider":0,"session":"","model":"","has_messages":true,"created":$(now),"updated":$(now)}]}
J
launch FAKE_REPLY_FILE=findings.txt
sleep 3
composer "change the port"; sleep 16
printf 'const port = 8080;\nmodule.exports = port;\n' > "$W/rtest/app.js"   # the turn's change (after its checkpoint)
click 783 617; sleep 2   # to the end of the thread
xdotool mousemove 340 225 click 3 2>/dev/null; sleep 1.5   # the message's menu
xdotool mousemove 445 304 2>/dev/null; sleep 1.5
for x in 600 690 705 714; do xdotool mousemove $x 304 2>/dev/null; sleep 0.4; done   # into the submenu, a step at a time (Wine)
xdotool mousedown 1 2>/dev/null; sleep 0.3; xdotool mouseup 1 2>/dev/null; sleep 20   # a review of this turn, from Claude
shot t164-cross
xdotool mousemove 400 671 click 1 2>/dev/null; sleep 12   # the chip: send its feedback back
finish
check "the review's findings are on the reviewed thread" '[f["title"] for f in thread(lambda t: t["uid"]=="r1")["findings"]["findings"]] == ["Cross finding"]'
check "sent back as a list, not JSON" 'any(e.get("c3")=="user" and "[major, correctness] app.js, line 1: Cross finding" in e.get("text","") for e in log("r1"))'
check "and marked sent" 'thread(lambda t: t["uid"]=="r1")["findings"]["findings"][0]["state"] == "sent"'
