# The plain-language mode (features/plain_ui.c, core/session.c, work/plain_lang, roadmap 25a): standard for the project
# (.c3code/language.json): the agent gets the rules with the first message, a one-line reminder after; strict for the
# thread: its rules again, at the new level; "Tighten this to plain language": a helper gets the rewrite request, and
# not the mode's own block.
rm -f "$W/proj/in.log"; rm -rf "$W/proj/.c3code"
fresh <<J
{"current":"p1","tabs":["p1"],"threads":[
 {"uid":"p1","title":"Plain","folder":"C:\\\\proj","mode":0,"provider":0,"session":"","model":"","created":$(now),"updated":$(now)}]}
J
launch 'FAKE_INPUT_LOG=C:\proj\in.log'
sleep 2
palette "plain language: for this project"; sleep 1.5; key s; sleep 1
composer "fix the port please"; sleep 9
composer "and the tests"; sleep 9
palette "plain language: for this thread"; sleep 1.5; key t; sleep 1
composer "third one"; sleep 9
typ "pls maybe look at the thing w/ the port"; sleep 0.5
palette "tighten this to plain language"; sleep 10
shot t87_plain_mode
finish
IN='exec("L=[l for l in read(W + \"/proj/in.log\").splitlines() if \"\\\"type\\\":\\\"user\\\"\" in l]", globals())'
check "the project's level kept in .c3code/language.json" 'json.loads(read(W + "/proj/.c3code/language.json"))["plain"] == "standard"'
check "the first message: the standard rules before it" "$IN"' or (len(L) >= 1 and "Plain-language mode (standard)" in L[0] and "10. Use simple, specific words" in L[0] and "11." not in L[0] and "fix the port please" in L[0])'
check "the next: a one-line reminder, not the rules again" "$IN"' or (len(L) >= 2 and "(Plain-language mode, standard: keep to its rules" in L[1] and "1. Keep sentences short" not in L[1] and "and the tests" in L[1])'
check "the thread on strict: its rules, at the new level; kept with the thread" "$IN"' or (len(L) >= 3 and "Plain-language mode (strict)" in L[2] and "14. Give numbers" in L[2] and "third one" in L[2] and j["threads"][0].get("plain") == "strict")'
check "tighten: the helper gets the rewrite request, not the mode's block before it" "$IN"' or any(l.find("Rewrite the request below") >= 0 and l.find("Rewrite the request below") < l.find("Plain-language mode (strict)") and "pls maybe look at the thing" in l for l in L)'
check "what the thread shows is what you typed" '[e["text"] for e in log("p1") if e.get("c3") == "user"][:3] == ["fix the port please", "and the tests", "third one"]'
rm -f "$W/proj/.c3code/language.json"   # (the project's level would hold for the tests after this one)
