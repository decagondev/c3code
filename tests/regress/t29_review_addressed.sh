# Review comments that last: a sent comment on a line the agent then changed is marked addressed after its turn;
# the commented line is highlighted in the diff.
source ./repo.sh
if ! make_repo; then echo "  skip  (no Git for Windows)"; return 0; fi
printf 'const port = Number(process.env.PORT) || 3000;\nmodule.exports = port;\n' > "$W/rtest/app.js"   # the agent's change
fresh <<J
{"current":"r1","tabs":["r1"],"threads":[{"uid":"r1","title":"R","folder":"C:\\\\rtest","mode":0,"provider":0,"session":"","model":"","has_messages":true,"created":$(now),"updated":$(now),
  "review":[{"path":"app.js","line":"+const port = process.env.PORT || 3000;","text":"validate the PORT value","state":"sent"},
            {"path":"app.js","line":" module.exports = port;","text":"export a function instead","state":"sent"}]}]}
J
launch
sleep 3; composer "done with the review?"; sleep 9
palette "review changes"; sleep 4; key Down; sleep 2
shot t29_review
finish
check "the changed line's comment is addressed" '[c["state"] for c in thread(lambda t: t["uid"]=="r1")["review"]] == ["addressed", "sent"]'
check "the thread says so" 'any("1 comment looks addressed" in e.get("text","") for e in log("r1"))'
