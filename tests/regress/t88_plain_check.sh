# The plain-language checker (features/plain_check.c, work/ste_check, roadmap 26a): a project on standard, an agent whose
# reply breaks the rules (the passive, a noun cluster, two instructions in a sentence); after the turn, its worst
# sentences go back to it to rewrite, at most twice a request; "check the last reply" marks them in the thread.
rm -f "$W/proj/in.log"
printf 'The value was changed by the deploy script that is run every night on the production database connection pool timeout setting. Run the tests and push the branch. It works.' > "$W/proj/reply.txt"
fresh <<J
{"current":"c1","tabs":["c1"],"settings":{"plain_handback":true},"threads":[
 {"uid":"c1","title":"Checked","folder":"C:\\\\proj","mode":0,"provider":0,"session":"","model":"","created":$(now),"updated":$(now)}]}
J
mkdir -p "$W/proj/.c3code"; printf '{"plain":"standard"}' > "$W/proj/.c3code/language.json"
launch 'FAKE_INPUT_LOG=C:\proj\in.log' 'FAKE_REPLY_FILE=C:\proj\reply.txt'
sleep 2
composer "say how the port is set"; sleep 32
palette "plain language: check the last reply"; sleep 2
shot t88_plain_check
finish
rm -f "$W/proj/.c3code/language.json" "$W/proj/reply.txt"
IN='exec("L=[json.loads(l) for l in read(W + \"/proj/in.log\").splitlines() if \"\\\"type\\\":\\\"user\\\"\" in l]; T=[json.dumps(x) for x in L]", globals())'
check "the worst sentences handed back to the agent, at most twice for the request" "$IN"' or (sum(1 for x in T if "Plain-language check (standard)" in x) == 2 and sum(1 for x in T if "say how the port is set" in x) == 1)'
check "what's handed back: the sentences and what they break, not the ones that keep to the rules" "$IN"' or any("The value was changed by the deploy script" in x and "passive" in x and "more than one instruction" in x and "It works." not in x for x in T)'
check "said in the thread when it hands them back" 'sum(1 for e in log("c1") if "The checker handed the worst sentences back" in e.get("text","")) == 2'
check "check the last reply: the marks in the thread" 'any(e.get("c3") == "plain_check" and "**was changed**" in e.get("text","") and "sentences keep to the rules" in e.get("text","") and "passive" in e.get("text","") for e in log("c1"))'
