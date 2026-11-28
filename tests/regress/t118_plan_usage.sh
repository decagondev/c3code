# How much of your plan is used (roadmap 58a): Usage (in the command palette) says it for each agent, asked of the agents
# themselves (Claude Code's get_usage, Codex's account/rateLimits/read, each in a short process of its own: no tokens):
# each window, how much is used and when it resets; and so does the agent doctor. An API key: no plan limits.
fresh <<J
{"current":"a1","tabs":["a1"],"threads":[
 {"uid":"a1","title":"Alpha task","folder":"C:\\\\proj","mode":0,"provider":0,"session":"","model":"","created":$(now),"updated":$(now)}]}
J
rm -f "$W"/proj/acc_u*.json "$APP/doctor.md"
probe() { (cd "$W/proj" && wine 'C:\c3\acc_probe.exe' "$@" </dev/null >/dev/null 2>&1); sleep 0.3; }
launch
sleep 3
palette "Usage"; sleep 1
probe 'C:\proj\acc_u1.json'
sleep 12
probe 'C:\proj\acc_u2.json'
shot t118_plan_usage
key Escape; sleep 1
palette "agent doctor"
for i in $(seq 1 200); do [ -f "$APP/doctor.md" ] && break; sleep 1; done; echo "  (doctor took about ${i}s)"
sleep 1
finish
launch FAKE_PLAN=apikey
sleep 3
palette "Usage"; sleep 12
probe 'C:\proj\acc_u3.json'
key Escape; sleep 1
finish
U='exec("def U(n): return json.loads(read(W + \"/proj/acc_u\" + str(n) + \".json\")).get(\"C3Report/text/value\", \"\")", globals())'
check "Usage opens, with your plans" "$U"' or "Your plans" in U(1)'
check "then Claude Code's plan: each window, how much is used, when it resets" "$U"' or all(s in U(2) for s in ("Claude Code, on the Max plan:", "The 5-hour window: 42% used, resets in 2 h 10 min.", "The week: 18% used, resets in 3 days.", "Fable, the week: 30% used", "Extra usage: off."))'
check "and Codex's" "$U"' or all(s in U(2) for s in ("Codex, on the Plus plan:", "The 5-hour window: 12% used, resets in 1 h 5 min.", "The week: 40% used, resets in 4 days."))'
check "the agent doctor says them too" '"- Your plan: Claude Code, on the Max plan:\n  - The 5-hour window: 42% used" in read(APP + "/doctor.md") and "- Your plan: Codex, on the Plus plan:\n  - The 5-hour window: 12% used" in read(APP + "/doctor.md")'
check "an API key: no plan limits, said" "$U"' or "Claude Code: no plan limits apply here (an API key, or a cloud provider)" in U(3)'
