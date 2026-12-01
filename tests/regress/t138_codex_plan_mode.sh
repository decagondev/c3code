# Codex's Plan mode (roadmap 80a): a Codex thread in Plan mode tells Codex so on each turn (collaborationMode plan),
# with a read-only sandbox (Plan mode alone doesn't stop changes); Codex's own questions are the form Claude's are
# (39a), "Codex asks"; its plan comes as a plan to approve: Keep planning sends what's in the message box, still in
# Plan mode; Implement goes back to the mode before Plan and sends "Implement the plan." in Default mode.
fresh <<J
{"current":"c1","tabs":["c1"],"threads":[{"uid":"c1","title":"C","folder":"C:\\\\proj","mode":4,"provider":1,"session":"","model":"","has_messages":false,"created":$(now),"updated":$(now)}]}
J
rm -f "$W/proj/fake_codex_log.txt"
launch FAKE_STEPS=1
composer "plan the db"; sleep 4
shot t138_codex_question
typ "Postgres"; key Return; sleep 4      # its question: answered in your own words (a choice's label)
shot t138_codex_plan
click 700 760; typ "add a cache too, then plan the db again"
key alt+d; sleep 4                       # Keep planning: your words go, still in Plan mode
typ "SQLite (Recommended)"; key Return; sleep 4
key alt+a; sleep 5                       # Implement: back to auto mode, "Implement the plan."
shot t138_codex_implemented
finish
L="$W/proj/fake_codex_log.txt"
starts() { echo "[l for l in read(\"$L\").splitlines() if l.startswith('<< ') and '\"turn/start\"' in l]"; }
said() { echo "any(\"$1\" in json.dumps(e, ensure_ascii=False) for e in log(\"c1\"))"; }
check "a thread in Plan mode starts read-only, and its turns say Plan mode" "any('\"thread/start\"' in l and 'read-only' in l for l in read(\"$L\").splitlines()) and (lambda s: len(s) == 3 and all('\"collaborationMode\":{\"mode\":\"plan\"' in x for x in s[:2]))($(starts))"
check "Codex's question: Codex asks, the form; your answer sent by its id" "$(said 'Codex asks you: Which database should the app use?') and any('\"id\":\"q-1\",\"result\":{\"answers\":{\"db\":{\"answers\":[\"Postgres\"]}}}' in l for l in read(\"$L\").splitlines()) and $(said 'Sent your answers to Codex.')"
check "its plan, to approve, in the thread in full, as Codex's" "any(e.get('c3') == 'codex_plan_review' and 'Use Postgres, as you chose.' in e.get('text', '') for e in log('c1')) and $(said 'Codex has a plan for you. Implement it: back to auto mode')"
check "Keep planning: your words sent, still in Plan mode" "$(said 'Kept planning: your words go to Codex.') and any('add a cache too' in x and '\"mode\":\"plan\"' in x for x in $(starts))"
check "Implement: back to auto, Implement the plan. in Default mode with auto's sandbox" "$(said 'Implementing the plan: back to auto mode.') and $(said 'Implemented, in Default mode (sandbox workspaceWrite).') and thread(lambda t: t['uid'] == 'c1')['mode'] == 1"
