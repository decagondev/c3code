# Codex's plan (roadmap 46a): its plan as it stands when the turn ends, as the checklist the other agents' plans use
# (done, now, to do), and why it last changed; once, not at each change.
fresh <<J
{"current":"c1","tabs":["c1"],"threads":[
 {"uid":"c1","title":"Codex task","folder":"C:\\\\proj","mode":2,"provider":1,"session":"","model":"","created":$(now),"updated":$(now)}]}
J
launch FAKE_CODEX_PLAN=1
sleep 3
composer "fix the port test"; sleep 5
key alt+a; sleep 3                      # (its first command asks: allow it)
key alt+a; sleep 5
shot t104_codex_plan
finish
check "its plan, as a checklist: done, now, to do" 'any(e.get("c3") == "plan" and [(x["content"], x["status"]) for x in e.get("entries", [])] == [("Read the failing test", "completed"), ("Fix the port parsing", "in_progress"), ("Run the tests", "pending")] for e in log("c1"))'
check "once, as the turn ends (not at each change)" 'sum(1 for e in log("c1") if e.get("c3") == "plan") == 1'
check "why it last changed, said" 'any(e.get("text","") == "Why Codex changed its plan: The test reads PORT as a string" for e in log("c1"))'
