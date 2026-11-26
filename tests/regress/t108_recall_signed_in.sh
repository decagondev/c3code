# What Claude Code recalled, and sign-ins that finished (roadmap 50a): the memories it brought into the turn, said
# (which, and whose); an MCP server's link question that the server says is done closes by itself, answered for you.
fresh <<J
{"current":"a1","tabs":["a1"],"threads":[
 {"uid":"a1","title":"Alpha task","folder":"C:\\\\proj","mode":0,"provider":0,"session":"","model":"","created":$(now),"updated":$(now)}]}
J
launch FAKE_ELICIT=url FAKE_ELICIT_COMPLETE=3000 FAKE_MEMORY=1 FAKE_STEPS=1
sleep 3
composer "open the issues"; sleep 9
shot t108_recall_signed_in
finish
check "the memories Claude recalled, which and whose" 'any(e.get("c3") == "info" and e.get("text","") == "Claude recalled 2 memories: style.md (yours), review-rules.md (your team\x27s)." for e in log("a1"))'
check "the server says its link is done: said" 'any(e.get("text","") == "The MCP server github says what its link asked for is done." for e in log("a1"))'
check "and the question answered for you, and closed" 'any("The MCP server got: accept" in json.dumps(e) for e in log("a1")) and any("The MCP server no longer needs an answer." in e.get("text","") for e in log("a1"))'
