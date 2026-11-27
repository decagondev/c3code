# Claude's own questions (AskUserQuestion, roadmap 39a): a question, not an approval: its window has each question as a
# choice that also takes your own words (one of a list: typed or chosen; several: Space chooses, and a box for your own
# words), what each choice means shown with it; everything that needs you lists it ("Claude asks you"), and Ctrl+J brings
# its window back, the keyboard where it was. Sent as Claude Code takes it (allow, the questions and their answers);
# Esc dismisses it (a deny that says so); a question withdrawn goes.
fresh <<J
{"current":"a1","tabs":["a1"],"threads":[{"uid":"a1","title":"A","folder":"C:\\\\proj","mode":0,"provider":0,"session":"","model":"","has_messages":false,"created":$(now),"updated":$(now)}]}
J
rm -f "$W/proj/acc_q.json"
launch FAKE_QUESTION=1 FAKE_STEPS=1
composer "set it up"; sleep 4
key Return; sleep 1                     # nothing chosen: said, not sent
key ctrl+shift+a; sleep 2               # everything that needs you
(cd "$W/proj" && wine 'C:\c3\acc_probe.exe' 'C:\proj\acc_q.json' </dev/null >/dev/null 2>&1)
key Escape; sleep 1
key ctrl+j; sleep 2                     # back to its window
shot t98_claude_questions
key Down; sleep 0.3; key Down; sleep 0.3   # Database: SQLite
key Tab; sleep 0.3; key space; sleep 0.3   # Checks: Tests
key Down; sleep 0.3; key Down; sleep 0.3; key space; sleep 0.3   # and Types
key Tab; sleep 0.3; typ "Spelling"      # and your own words
key Return; sleep 4
finish
launch FAKE_QUESTION=1 FAKE_STEPS=1
composer "again"; sleep 4
typ "MariaDB"; key Escape; sleep 4      # Esc: dismissed
finish
launch FAKE_QUESTION=1 FAKE_QUESTION_WITHDRAW=2500 FAKE_STEPS=1
composer "one more"; sleep 4
for i in $(seq 1 40); do grep -q "Claude no longer needs an answer." "$APP/threads/a1.jsonl" 2>/dev/null && break; sleep 0.5; done; sleep 1   # (its withdrawal, however slow the machine)
finish
said() { echo "any(\"$1\" in json.dumps(e, ensure_ascii=False) for e in log(\"a1\"))"; }
acc() { echo "(lambda a: $1)(json.loads(read(W + '/proj/acc_q.json')))"; }
check "the question said in the thread, as Claude's" "$(said 'Claude asks you: Claude has 2 questions for you. First: Which database should the app use?')"
check "nothing chosen: said (to a screen reader too), not sent" "$(acc 'a["announcer"]["name"] == "Database: choose one, or answer in your own words."')"
check "everything that needs you lists it: Claude asks you, and what" "$(acc '"Claude asks you" in json.dumps(a["C3Inbox/list"]) and "Which database" in json.dumps(a["C3Inbox/list"])')"
check "several of a list: each choice with what it means" "$(acc '"Types \u2014 The type checker" in json.dumps(a.get("C3McpAsk/list", {}), ensure_ascii=False)')"
check "sent as Claude Code takes it: the questions, and each one's answer (several joined, your own words too)" "$(said "Claude's question: allowed with its questions, answers='Which database should the app use?':'SQLite','Which checks should run before each commit?':'Tests, Types, Spelling'.") and $(said 'Sent your answers to Claude.')"
check "Esc dismisses it: a deny that says so" "$(said "Claude's question: denied answers=none message=The user dismissed the questions without answering..") and $(said "Dismissed Claude's questions.")"
check "a question withdrawn: gone, said" "$(said 'Claude no longer needs an answer.') and $(said "Claude's question: withdrawn")"
