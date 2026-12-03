# What Claude Code did to the repository, followed (roadmap 91a): the stand-in Claude commits and pushes, saying it as
# Claude Code 2.1.334 does (vcs_state_changed as each git command ends; the tool's gitOperation); the thread says what it
# did, with the commit's short id and branch; and its push is followed as c3code's own is: CI is watched, as the
# project asks.
fresh <<J
{"current":"a1","tabs":["a1"],"settings":{"ci_watch_seconds":600,"projects":{"c:\\\\proj":{"ci_autofix":"yes"}}},"threads":[
 {"uid":"a1","title":"Alpha task","folder":"C:\\\\proj","mode":0,"provider":0,"session":"","model":"","created":$(now),"updated":$(now)}]}
J
launch FAKE_STEPS=1
sleep 3
composer "please commit and push"; sleep 8
shot t149_agent_git
finish
check "what it did, said: the commit's short id and branch, and the push" 'any(e.get("c3") == "info" and e.get("text","") == "Claude Code committed fc86089 on main and pushed main." for e in log("a1"))'
check "said once, with the tool's result (the signals only look again)" 'sum(1 for e in log("a1") if e.get("c3") == "info" and "Claude Code committed" in e.get("text","")) == 1'
check "its push followed as c3code's own: CI watched, as the project asks" 'any(e.get("text","").startswith("Watching CI for this branch") for e in log("a1"))'
