# Claude's plan, to approve (ExitPlanMode, roadmap 40a): the plan in the thread in full; the approval bar's answers are
# Approve, Approve then the mode Claude Code suggests, and Keep planning, which sends what you've typed in the message
# box (and empties it); the thread's mode follows what Claude Code says it is.
fresh <<J
{"current":"a1","tabs":["a1"],"threads":[{"uid":"a1","title":"A","folder":"C:\\\\proj","mode":2,"provider":0,"session":"","model":"","has_messages":false,"created":$(now),"updated":$(now)}]}
J
rm -f "$W/proj/acc_plan.json"
launch FAKE_PLAN=1 FAKE_STEPS=1
composer "plan the notes table"; sleep 4
(cd "$W/proj" && wine 'C:\c3\acc_probe.exe' 'C:\proj\acc_plan.json' </dev/null >/dev/null 2>&1)
shot t99_claude_plan
key alt+y; sleep 4                      # Approve, then accept edits
finish
launch FAKE_PLAN=none FAKE_STEPS=1
composer "and the tags table"; sleep 4
click 700 760; typ "Use one table for both"; key alt+d; sleep 4   # Keep planning, with your words
finish
launch FAKE_PLAN=none FAKE_STEPS=1
composer "plan again"; sleep 4
key alt+a; sleep 4                      # Approve
finish
said() { echo "any(\"$1\" in json.dumps(e, ensure_ascii=False) for e in log(\"a1\"))"; }
acc() { echo "(lambda a: $1)(json.loads(read(W + '/proj/acc_plan.json')))"; }
check "the plan in the thread, in full, as one to approve" "any(e.get('c3') == 'plan_review' and '3. Run the tests.' in e.get('text', '') for e in log('a1')) and $(said 'Claude has a plan for you to approve.')"
check "the approval bar: Approve, Approve then accept edits, Keep planning" "$(acc "(lambda names: 'Approve' in names and 'Approve, then accept edits' in names and 'Keep planning' in names)([v.get('name') for k, v in a.items() if k.startswith('control')])")"
check "approved, then the suggested mode: Claude Code told, with the plan" "$(said 'The plan: approved, then acceptEdits with the plan.') and $(said 'Plan approved; Claude Code will accept edits from here.')"
check "the thread's mode follows what Claude Code says" "$(said 'Claude Code is now in acceptEdits mode.') and j['threads'][0]['mode'] == 1"
check "keep planning: what you typed in the message box goes with it" "$(said 'The plan: sent back: Use one table for both.') and $(said 'Sent the plan back to keep planning: Use one table for both')"
check "approved, no mode offered: an allow" "$(said 'The plan: approved with the plan.') and $(said 'Plan approved.')"
