# Claude's steps said by what they do (roadmap 82): a step whose tool has none of the common fields (a file, a command,
# a pattern, an address, a query, a description) says the tool's own: a skill, a wake-up, a schedule, a message, a
# notebook (its path a link, as a file's is) and a worktree. What each says is in the screenshot.
fresh <<J
{"current":"k1","tabs":["k1"],"threads":[
 {"uid":"k1","title":"Tools","folder":"C:\\\\proj","mode":0,"provider":0,"session":"","model":"","created":$(now),"updated":$(now)}]}
J
printf '{"cells":[]}\n' > "$W/proj/analysis.ipynb"   # the notebook it edits, there to open
launch FAKE_STEPS=1
composer "use the tools"; sleep 6
shot t140_claude_step_details
rm -f "$W/proj/analysis.ipynb"
finish
E='exec("def U(): return [b for e in log(\"k1\") if e.get(\"type\") == \"assistant\" for b in e.get(\"message\",{}).get(\"content\",[]) if b.get(\"type\") == \"tool_use\"]", globals())'
check "the steps, each kept with its input" "$E"' or [b["name"] for b in U()][:6] == ["Skill", "ScheduleWakeup", "CronCreate", "SendMessage", "NotebookEdit", "ExitWorktree"]'
check "and the turn ended" "any(e.get('type') == 'result' for e in log('k1'))"
