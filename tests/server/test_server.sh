#!/bin/bash
# The headless server, natively: token, new thread, a turn with the (native) stand-in Claude, persistence across a restart,
# and resuming the agent's session afterwards. Run with: make server-test
cd "$(dirname "$0")/../.."
set -u
B=build; T=$(mktemp -d); PORT=8791; TOK=servertesttoken
gcc -O2 -w -o $B/fake_claude_native tests/fake_claude.c -lpthread || exit 2
gcc -O2 -w -o $B/fake_codex_native tests/fake_codex.c -lpthread || exit 2
gcc -O2 -w -o $B/fake_acp_native tests/fake_acp.c -lpthread || exit 2
mkdir -p "$T/proj" "$T/cproj" "$T/gproj" "$T/uproj" "$T/data"
FAILS=0
ok() { if eval "$2"; then echo "  ok    $1"; else echo "  FAIL  $1"; FAILS=$((FAILS + 1)); fi; }
start() { C3CODE_LINEAR_URL=http://127.0.0.1:38896/graphql FAKE_INPUT_LOG="$T/in.log" C3_TEST_LF_KEY=sk-lf-9 C3CODE_TRACE_EXPORT_MS=400 FAKE_STREAM_MS=${SLOW_MS:-10} FAKE_STEPS=${SLOW_STEPS:-2} ./$B/c3code-server --port $PORT --token $TOK --data "$T/data" --claude "$PWD/$B/fake_claude_native" --codex "$PWD/$B/fake_codex_native" --grok "$PWD/$B/fake_acp_native" --cursor "$PWD/$B/fake_acp_native" >> "$T/out.txt" 2>&1 & SPID=$!; sleep 0.8; }   # (appended: a server that stops early says who stopped it)
stops() { grep -h 'c3code-server: stopped' "$T/out.txt" 2>/dev/null >> "$T.stops"; }   # (kept before the data folder starts again)
api() { curl -s -H "Authorization: Bearer $TOK" ${2:+-d "$2"} "http://127.0.0.1:$PORT$1"; }
wait_appr() { for i in $(seq 1 60); do api "/api/thread?id=$1" | grep -q '"approval"' && return 0; sleep 0.3; done; return 1; }
wait_idle() { for i in $(seq 1 60); do api "/api/thread?id=$1" | grep -q '"busy":false' && return 0; sleep 0.3; done; return 1; }
start
ok "it prints the link with the token" "grep -q 'http://127.0.0.1:$PORT/?t=$TOK' '$T/out.txt'"
ok "no token: refused" "[ \"\$(curl -s -o /dev/null -w '%{http_code}' http://127.0.0.1:$PORT/api/threads)\" = 401 ]"
ok "the page, with the token" "curl -s 'http://127.0.0.1:$PORT/?t=$TOK' | grep -q '<title>c3code</title>'"
ok "a folder that doesn't exist: refused" "api /api/new '{\"folder\":\"$T/nope\"}' | grep -q \"doesn't exist\""
ID=$(api /api/new "{\"folder\":\"$T/proj\"}" | python3 -c "import json,sys; print(json.load(sys.stdin)['id'])")
ok "a new thread" "[ -n '$ID' ]"
api /api/send "{\"id\":$ID,\"text\":\"hello server\"}" >/dev/null
ok "the turn finished" "wait_idle $ID"
api "/api/thread?id=$ID" > "$T/md.json"   # agent text goes to a file and is grepped there: never through the shell
ok "the conversation has the message, the reply and the tools" "grep -q 'hello server' '$T/md.json' && grep -q 'The port is set' '$T/md.json' && grep -q 'Read' '$T/md.json'"
ok "the result line, with time and cost" "grep -q 'Done in' '$T/md.json'"
ok "traces: the turn as an invoke_agent span, its tool steps as children, tokens and cost, and no content" "python3 tests/server/check_traces.py '$T/data' claude $(grep -o '"[0-9.]*"' src/core/version.h | tr -d '"')"
ok "traces: on, without content, by default" "api /api/traces | python3 -c \"import json,sys; o=json.load(sys.stdin); sys.exit(0 if o['record'] and not o['content'] and len(o['days'])==1 else 1)\""
api /api/traces '{"content":true}' >/dev/null
kill -TERM $SPID; wait $SPID 2>/dev/null
ok "it stopped cleanly" "grep -q 'stopped' '$T/out.txt'"
start
ok "after a restart: the thread is back" "api /api/threads | grep -q 'hello server'"
ok "with its conversation" "api '/api/thread?id=1' | grep -q 'The port is set'"
rm -f "$T/proj/fake_claude_args.txt"
api /api/send '{"id":1,"text":"and again"}' >/dev/null
wait_idle 1 >/dev/null
ok "the agent resumed its session" "grep -q -- '--resume sess-fake' '$T/proj/fake_claude_args.txt'"
ok "and the new turn is in the conversation" "api '/api/thread?id=1' | grep -q 'and again'"
ok "traces: with content turned on (kept after a restart), the prompt and the reply in the span" "python3 tests/server/check_traces.py '$T/data' content 'and again' && api /api/traces | grep -q '\"content\":true'"
api /api/traces '{"record":false}' >/dev/null
NTR=$(python3 tests/server/check_traces.py "$T/data" count)
# Codex: approvals answered through the API, then resuming its thread after a restart
ok "an unknown agent: refused" "api /api/new '{\"folder\":\"$T/cproj\",\"agent\":\"no-such-agent\"}' | grep -q 'unknown agent'"
CXID=$(api /api/new "{\"folder\":\"$T/cproj\",\"agent\":\"codex\"}" | python3 -c "import json,sys; print(json.load(sys.stdin)['id'])")
api /api/send "{\"id\":$CXID,\"text\":\"do the task\"}" >/dev/null
ok "Codex asks to run a command" "wait_appr $CXID && api '/api/thread?id=$CXID' | grep -q 'npm test'"
api /api/approve "{\"id\":$CXID,\"choice\":0}" >/dev/null
ok "then to edit a file" "sleep 0.5; wait_appr $CXID && api '/api/thread?id=$CXID' | grep -q '\"file\":true'"
api /api/approve "{\"id\":$CXID,\"choice\":0}" >/dev/null
ok "the Codex turn finished" "wait_idle $CXID"
ok "traces: turned off, nothing more recorded" "[ \"\$(python3 tests/server/check_traces.py '$T/data' count)\" = '$NTR' ]"
api /api/traces '{"record":true,"content":false}' >/dev/null
ok "Codex got both decisions" "[ \$(grep -o '\"decision\":\"accept\"' '$T/cproj/fake_codex_log.txt' | wc -l) -eq 2 ]"
ok "the conversation shows the approvals and the reply" "api '/api/thread?id=$CXID' | grep -q 'Approved' && api /api/threads | grep -q 'Codex'"
kill -TERM $SPID; wait $SPID 2>/dev/null
start
CX2=$(api /api/threads | python3 -c "import json,sys; print([t['id'] for t in json.load(sys.stdin) if t['agent']=='Codex'][0])")
api /api/send "{\"id\":$CX2,\"text\":\"one more thing\"}" >/dev/null
sleep 2
ok "after a restart, Codex resumes its thread" "grep -q 'thread/resume' '$T/cproj/fake_codex_log.txt'"
# ACP agents (Grok, and Cursor with its sign-in): permissions answered through the API
acp_turn() {   # acp_turn agent folder: a turn, answering every permission request on the way
    local id; id=$(api /api/new "{\"folder\":\"$2\",\"agent\":\"$1\"}" | python3 -c "import json,sys; print(json.load(sys.stdin)['id'])")
    api /api/send "{\"id\":$id,\"text\":\"hello $1\"}" >/dev/null
    ASKED=0
    for i in $(seq 1 80); do
        R=$(api "/api/thread?id=$id")
        if echo "$R" | grep -q '"approval"'; then ASKED=$((ASKED + 1)); api /api/approve "{\"id\":$id,\"choice\":0}" >/dev/null; fi
        echo "$R" | grep -q '"busy":false' && [ $i -gt 2 ] && break
        sleep 0.3
    done
    api "/api/thread?id=$id" > "$T/acp.json"
}
acp_turn grok "$T/gproj"
ok "Grok asked for permission, and got it" "[ $ASKED -ge 1 ] && grep -q 'Approved' '$T/acp.json'"
ok "the Grok turn finished, with its reply" "grep -q 'Done' '$T/acp.json' && grep -q 'hello grok' '$T/acp.json' && ! grep -q 'Error' '$T/acp.json'"
ok "traces: an ACP agent's turn too (Grok)" "python3 tests/server/check_traces.py '$T/data' agent grok"
acp_turn cursor "$T/uproj"
ok "Cursor (signed in) ran a turn too" "grep -q 'Done' '$T/acp.json' && ! grep -q 'Error' '$T/acp.json'"
ok "the list names the agents" "api /api/threads | grep -q '\"agent\":\"Grok\"' && api /api/threads | grep -q '\"agent\":\"Cursor\"'"
# --- review: what changed in a thread's folder ---
mkdir -p "$T/rv" && (cd "$T/rv" && git init -q && git config user.email t@t && git config user.name T && printf 'one\ntwo\n' > app.js && git add -A && git commit -qm init && printf 'one\nTWO\nthree\n' > app.js && printf 'x\n' > new.txt)
RID=$(api /api/new "{\"folder\":\"$T/rv\"}" | python3 -c "import json,sys; print(json.load(sys.stdin)['id'])")
ok "review: the changes, with their lines" "api '/api/changes?id=$RID' | python3 -c \"import json,sys; f={x['path']:x for x in json.load(sys.stdin)['files']}; sys.exit(0 if f['app.js']['add']==2 and f['app.js']['del']==1 and f['new.txt']['untracked'] else 1)\""
ok "review: a file's diff" "api '/api/diff?id=$RID&path=app.js' | grep -q '+TWO'"
ok "review: a path outside the repository is refused" "curl -s -o /dev/null -w '%{http_code}' -H 'Authorization: Bearer $TOK' 'http://127.0.0.1:$PORT/api/diff?id=$RID&path=../x' | grep -q 400"
api /api/revert "{\"id\":$RID,\"path\":\"app.js\"}" > /dev/null
ok "review: put back as committed" "[ \"\$(cat '$T/rv/app.js')\" = \"\$(printf 'one\ntwo')\" ]"
api /api/commit "{\"id\":$RID,\"message\":\"Add new.txt\"}" > /dev/null
ok "review: committed: nothing left, and the message kept" "api '/api/changes?id=$RID' | grep -q '\"files\":\\[\\]' && (cd '$T/rv' && git log -1 --format=%s) | grep -q 'Add new.txt'"

# --- explain: the last turn's changes, from git and what the agent said ---
printf 'TOKEN=ghp_abcdefghijklmnopqrstuvwxyz0123456789\n' > "$T/rv/.env"
printf 'y\n' > "$T/rv/b.txt"
ok "explain: what changed, the riskiest first, nothing invented" "api '/api/explain?id=$RID' | python3 -c \"import json,sys; m=json.load(sys.stdin)['markdown']; sys.exit(0 if 'files changed' in m and m.find('### .env') >= 0 and m.find('### .env') < m.find('### b.txt') and 'Created (1 lines)' in m else 1)\""

# --- the definition of done: the repository's .c3code/done.json after a turn ---
mkdir -p "$T/dd/.c3code" && (cd "$T/dd" && git init -q && git config user.email t@t && git config user.name T && echo a > a.txt && git add -A && git commit -qm init)
printf '{"checks":[{"name":"tests","run":"echo all good"},{"name":"lint","run":"echo lint broke; exit 3"}],"fix_rounds":1}' > "$T/dd/.c3code/done.json"
DID=$(api /api/new "{\"folder\":\"$T/dd\"}" | python3 -c "import json,sys; print(json.load(sys.stdin)['id'])")
api /api/send "{\"id\":$DID,\"text\":\"tidy up\"}" > /dev/null
wait_idle $DID; sleep 2; wait_idle $DID; sleep 2; wait_idle $DID
ok "done: after a turn, every check, the failure with its output" "api '/api/thread?id=$DID' | python3 -c \"import json,sys; m=json.load(sys.stdin)['markdown']; sys.exit(0 if 'Not done yet:' in m and '\u2713 tests' in m and '\u2717 lint (exit 3)' in m and 'lint broke' in m else 1)\""
ok "done: the thread says not done" "api /api/threads | python3 -c \"import json,sys; t=[x for x in json.load(sys.stdin) if x['id']==$DID][0]; sys.exit(0 if t['done']==2 else 1)\""
ok "done: handed back once; the fix turn changed nothing, so no second run" "api '/api/thread?id=$DID' | python3 -c \"import json,sys; m=json.load(sys.stdin)['markdown']; sys.exit(0 if m.count('round 1 of 1')==1 and m.count('Not done yet:')==1 and 'definition of done' in m else 1)\""

# --- rewind: back to before a request: the files then, a new thread from there ---
mkdir -p "$T/rw" && (cd "$T/rw" && git init -q && git config user.email t@t && git config user.name T && echo 'v0' > app.js && git add -A && git commit -qm init)
WID=$(api /api/new "{\"folder\":\"$T/rw\"}" | python3 -c "import json,sys; print(json.load(sys.stdin)['id'])")
api /api/send "{\"id\":$WID,\"text\":\"first request\"}" > /dev/null; wait_idle $WID
echo 'version A' > "$T/rw/app.js"
api /api/send "{\"id\":$WID,\"text\":\"second request\"}" > /dev/null; wait_idle $WID
echo 'version B' > "$T/rw/app.js"
ok "rewind: the requests listed, the checkpoints out of sight" "api '/api/thread?id=$WID' | python3 -c \"import json,sys; t=json.load(sys.stdin); sys.exit(0 if [q['text'] for q in t['requests']]==['first request','second request'] and 'checkpoint' not in t['markdown'] else 1)\""
E2=$(api "/api/thread?id=$WID" | python3 -c "import json,sys; print(json.load(sys.stdin)['requests'][1]['entry'])")
NID=$(api /api/rewind "{\"id\":$WID,\"entry\":$E2}" | python3 -c "import json,sys; r=json.load(sys.stdin); print(r['id'] if r['restored'] and r['request']=='second request' else 'no')")
ok "rewind: the files back as they were before the second request" "[ \"\$(cat '$T/rw/app.js')\" = 'version A' ] && [ '$NID' != 'no' ]"
ok "rewind: a new thread with the first request, not the second" "api '/api/thread?id=$NID' | python3 -c \"import json,sys; t=json.load(sys.stdin); sys.exit(0 if [q['text'] for q in t['requests']]==['first request'] and 'Rewound to before' in t['markdown'] else 1)\""
rm -f "$T/rw/fake_claude_msgs.txt"
api /api/send "{\"id\":$NID,\"text\":\"second request, changed\"}" > /dev/null; wait_idle $NID
ok "rewind: the agent went on from its own session, up to there (roadmap 67b), not from an account of it" "grep -q -- '--fork-session --resume-session-at fake-a-' '$T/rw/fake_claude_args.txt' && grep -q -- '--resume-drops-turn ' '$T/rw/fake_claude_args.txt' && ! grep -q 'Earlier in this conversation' '$T/rw/fake_claude_msgs.txt' && api '/api/thread?id=$NID' | grep -q 'Claude Code went on from its own session, up to there'"
ok "rewind: each turn's own ids kept, out of sight" "api '/api/thread?id=$WID' | python3 -c \"import json,sys; t=json.load(sys.stdin); sys.exit(0 if 'turn_ids' not in t['markdown'] and 'fake-a-' not in t['markdown'] else 1)\""

# --- sandbox: the project's policy, through each agent's own sandbox (Linux: Claude's and Codex's are real) ---
mkdir -p "$T/sb/.c3code" "$T/sbs/.c3code" && printf '{"files":"project","network":false}' > "$T/sb/.c3code/sandbox.json" && printf '{"strict":true}' > "$T/sbs/.c3code/sandbox.json"
SBC=$(api /api/new "{\"folder\":\"$T/sb\"}" | python3 -c "import json,sys; print(json.load(sys.stdin)['id'])")
api /api/send "{\"id\":$SBC,\"text\":\"hi\"}" > /dev/null; wait_idle $SBC
ok "sandbox: Claude launched in its sandbox, no unsandboxed escape" "grep -q '\"sandbox\":{\"enabled\":true,\"allowUnsandboxedCommands\":false' '$T/sb/fake_claude_args.txt'"
ok "sandbox: the thread says it's enforced" "api /api/threads | python3 -c \"import json,sys; t=[x for x in json.load(sys.stdin) if x['id']==$SBC][0]; sys.exit(0 if t['sandbox']==2 else 1)\" && api '/api/thread?id=$SBC' | grep -q 'Sandboxed: files in the project only'"
SBX=$(api /api/new "{\"folder\":\"$T/sb\",\"agent\":\"codex\"}" | python3 -c "import json,sys; print(json.load(sys.stdin)['id'])")
api /api/send "{\"id\":$SBX,\"text\":\"hi\"}" > /dev/null; sleep 2
ok "sandbox: Codex in workspace-write, no network, in its thread (not -c: roadmap 161)" "grep 'thread/start' '$T/sb/fake_codex_log.txt' | grep -q '\"sandbox\":\"workspace-write\"' && grep 'thread/start' '$T/sb/fake_codex_log.txt' | grep -q '\"sandbox_workspace_write\":{\"network_access\":false}' && ! grep -q sandbox_mode '$T/sb/fake_codex_args.txt'"
api /api/approve "{\"id\":$SBX,\"choice\":2}" > /dev/null 2>&1
SBG=$(api /api/new "{\"folder\":\"$T/sbs\",\"agent\":\"grok\"}" | python3 -c "import json,sys; print(json.load(sys.stdin)['id'])")
api /api/send "{\"id\":$SBG,\"text\":\"hi\"}" > /dev/null; sleep 1
ok "sandbox: strict, and this agent has none: it doesn't start" "api '/api/thread?id=$SBG' | grep -q \"won't start\""

# --- what's in the context: the agent's instruction files, the conversation, and what c3code can't see ---
python3 -c "open('$T/rw/CLAUDE.md','w').write('# Rules\\n' + 'Use tabs. ' * 399)"
ok "context: the instruction file and its size, the conversation, and what can't be seen" "api '/api/context?id=$WID' | python3 -c \"import json,sys; m=json.load(sys.stdin)['markdown']; sys.exit(0 if 'CLAUDE.md: about 1.0k tokens' in m and 'Your messages and its replies' in m and 'hasn' in m else 1)\""

# --- the outline: each request, in order ---
ok "outline: every request, in order" "api '/api/outline?id=$WID' | python3 -c \"import json,sys; m=json.load(sys.stdin)['markdown']; sys.exit(0 if '**2 requests**' in m and 0 <= m.find('1. **first request**') < m.find('2. **second request**') else 1)\""

# --- the engine's richer events, end to end: an ACP agent's plan, and Codex's edit with its diff ---
PID2=$(api /api/new "{\"folder\":\"$T\",\"agent\":\"grok\"}" | python3 -c "import json,sys; print(json.load(sys.stdin)['id'])")
api /api/send "{\"id\":$PID2,\"text\":\"show a plan\"}" > /dev/null; wait_idle $PID2
ok "plans: the agent's plan as a checklist, the step under way marked" "api '/api/thread?id=$PID2' | python3 -c \"import json,sys; m=json.load(sys.stdin)['markdown']; sys.exit(0 if '**Plan**' in m and '- [x] Read app.js' in m and '- [ ] Make the port configurable *(now)*' in m and '- [ ] Run the tests' in m else 1)\""
DID2=$(api /api/new "{\"folder\":\"$T\",\"agent\":\"codex\"}" | python3 -c "import json,sys; print(json.load(sys.stdin)['id'])")
api /api/send "{\"id\":$DID2,\"text\":\"edit the file\"}" > /dev/null; wait_idle $DID2
ok "diffs: Codex's edit, with its diff as a block" "api '/api/thread?id=$DID2' | python3 -c \"import json,sys; m=json.load(sys.stdin)['markdown']; sys.exit(0 if chr(96)*3 + 'diff' in m and '+const port = process.env.PORT || 3000;' in m and 'Edited app.js.' in m else 1)\""

# --- the project's MCP servers reach an ACP agent's session (the server reads .mcp.json, as the desktop does) ---
mkdir -p "$T/mc" && (cd "$T/mc" && git init -q) && printf '{"mcpServers":{"docs":{"command":"docs-mcp","args":["--stdio"]}}}' > "$T/mc/.mcp.json"
MID=$(api /api/new "{\"folder\":\"$T/mc\",\"agent\":\"grok\"}" | python3 -c "import json,sys; print(json.load(sys.stdin)['id'])")
api /api/send "{\"id\":$MID,\"text\":\"hi\"}" > /dev/null; wait_idle $MID
ok "mcp: the project's MCP servers in the ACP agent's session" "grep -q 'session/new' '$T/mc/fake_acp_log.txt' && grep 'session/new' '$T/mc/fake_acp_log.txt' | grep -q 'docs-mcp'"

# --- a turn's changes, undo and redo (3e): the server, as the desktop ---
mkdir -p "$T/ud" && (cd "$T/ud" && git init -q && git config user.email t@t && git config user.name T && echo v0 > app.js && printf 'fake_*\n' > .gitignore && git add -A && git commit -qm init)   # (the stand-in's own logs: ignored, as in the desktop's tests)
UID2=$(api /api/new "{\"folder\":\"$T/ud\"}" | python3 -c "import json,sys; print(json.load(sys.stdin)['id'])")
api /api/send "{\"id\":$UID2,\"text\":\"touch a file\"}" > /dev/null; wait_idle $UID2
ok "changes: the turn's change summary, in the desktop's words" "api '/api/thread?id=$UID2' | python3 -c \"import json,sys; m=json.load(sys.stdin)['markdown']; sys.exit(0 if '*1 file changed, +1 \\u22120*' in m else 1)\""
api /api/undo "{\"id\":$UID2}" > /dev/null
ok "undo: the turn's new file gone, said so" "[ ! -f '$T/ud/touched.txt' ] && api '/api/thread?id=$UID2' | grep -q 'Undone: files are back to how they were before that turn (1 new file removed).'"
api /api/redo "{\"id\":$UID2}" > /dev/null
ok "redo: it's back" "[ -f '$T/ud/touched.txt' ] && api '/api/thread?id=$UID2' | grep -q 'Redone: files are back to how they were before the undo.'"
ok "redo twice: nothing to redo" "api /api/redo '{\"id\":$UID2}' | grep -q 'nothing to redo'"

# --- loops on the server (work/loop_core): custom with a limit, QA green already, QA failing, stopped ---
mkdir -p "$T/lp" && (cd "$T/lp" && git init -q && git config user.email t@t && git config user.name T && echo v0 > app.js && printf 'fake_*\n' > .gitignore && git add -A && git commit -qm init)
loop_state() { api /api/loops | python3 -c "import json,sys; print([l['state'] for l in json.load(sys.stdin)['loops'] if l['id']==$1][0])"; }
loop_wait() { for i in $(seq 1 80); do s=$(loop_state $1); case "$s" in working|checking|starting) sleep 0.25;; *) echo "$s"; return;; esac; done; echo "timeout"; }
LT=$(api /api/new "{\"folder\":\"$T/lp\"}" | python3 -c "import json,sys; print(json.load(sys.stdin)['id'])")
L1=$(api /api/loops "{\"id\":$LT,\"kind\":\"custom\",\"goal\":\"tidy the code\",\"max_iterations\":2}" | python3 -c "import json,sys; print(json.load(sys.stdin)['id'])")
ok "loops: a custom loop runs its iterations, then stops at its limit" "[ \"\$(loop_wait $L1)\" = limit ] && api '/api/thread?id=$LT' | python3 -c \"import json,sys; m=json.load(sys.stdin)['markdown']; sys.exit(0 if 'Loop iteration 1' in m and 'Loop iteration 2' in m and 'Loop stopped after 2 iterations' in m else 1)\""
LT2=$(api /api/new "{\"folder\":\"$T/lp\"}" | python3 -c "import json,sys; print(json.load(sys.stdin)['id'])")
L2=$(api /api/loops "{\"id\":$LT2,\"kind\":\"qa\",\"check\":\"true\"}" | python3 -c "import json,sys; print(json.load(sys.stdin)['id'])")
ok "loops: QA, green already: done before any turn" "[ \"\$(loop_wait $L2)\" = done ] && api '/api/thread?id=$LT2' | grep -q 'the tests already pass: nothing to fix'"
LT3=$(api /api/new "{\"folder\":\"$T/lp\"}" | python3 -c "import json,sys; print(json.load(sys.stdin)['id'])")
L3=$(api /api/loops "{\"id\":$LT3,\"kind\":\"qa\",\"check\":\"false\",\"max_iterations\":1}" | python3 -c "import json,sys; print(json.load(sys.stdin)['id'])")
ok "loops: QA, failing: the check shown, an iteration, then the limit" "[ \"\$(loop_wait $L3)\" = limit ] && api '/api/thread?id=$LT3' | python3 -c \"import json,sys; m=json.load(sys.stdin)['markdown']; sys.exit(0 if 'Check \\\\x60false\\\\x60: failed' in m.replace(chr(96), '\\\\x60') and 'Loop iteration 1' in m else 1)\""
LT4=$(api /api/new "{\"folder\":\"$T/lp\"}" | python3 -c "import json,sys; print(json.load(sys.stdin)['id'])")
L4=$(api /api/loops "{\"id\":$LT4,\"kind\":\"custom\",\"goal\":\"x\",\"max_iterations\":50}" | python3 -c "import json,sys; print(json.load(sys.stdin)['id'])")
api /api/loops/stop "{\"loop\":$L4}" > /dev/null
ok "loops: stopped by you" "[ \"\$(loop_state $L4)\" = stopped ] && api '/api/thread?id=$LT4' | grep -q 'stopped by you'"

# --- worktree threads on the server (git/git_core, as the desktop's): made, merge refused while dirty, merged, discarded ---
mkdir -p "$T/wt/app" && (cd "$T/wt/app" && git init -q -b main && git config user.email t@t && git config user.name T && echo v0 > a.txt && printf 'fake_*\n' > .gitignore && git add -A && git commit -qm init)
WR=$(api /api/new "{\"folder\":\"$T/wt/app\",\"worktree\":\"fix it\"}")
WTID=$(echo "$WR" | python3 -c "import json,sys; print(json.load(sys.stdin)['id'])")
ok "worktree: a thread on its own branch, beside the repository" "echo '$WR' | grep -q '\"branch\":\"c3/fix-it\"' && [ -d '$T/wt/app.worktrees/fix-it' ]"
api /api/send "{\"id\":$WTID,\"text\":\"touch a file\"}" > /dev/null; wait_idle $WTID
ok "worktree: merge refused while there are uncommitted changes" "api /api/worktree/merge '{\"id\":$WTID}' | grep -q 'Commit them first'"
(cd "$T/wt/app.worktrees/fix-it" && git add -A && git -c user.name=t -c user.email=t@t commit -qm touched)
api /api/worktree/merge "{\"id\":$WTID}" > /dev/null
ok "worktree: merged back, in the desktop's words; the worktree gone" "[ -f '$T/wt/app/touched.txt' ] && [ ! -d '$T/wt/app.worktrees/fix-it' ] && api '/api/thread?id=$WTID' | grep -q 'Merged c3/fix-it into main.'"
WD=$(api /api/new "{\"folder\":\"$T/wt/app\",\"worktree\":\"try this\"}" | python3 -c "import json,sys; print(json.load(sys.stdin)['id'])")
api /api/worktree/discard "{\"id\":$WD}" > /dev/null
ok "worktree: discarded, folder and branch deleted" "[ ! -d '$T/wt/app.worktrees/try-this' ] && ! (cd '$T/wt/app' && git branch --list 'c3/try-this' | grep -q try)"

# --- live events: /api/events ---
curl -s -N -H "Authorization: Bearer $TOK" "http://127.0.0.1:$PORT/api/events" > "$T/events.txt" 2>/dev/null & EPID=$!
sleep 0.5
EID=$(api /api/new "{\"folder\":\"$T/proj\"}" | python3 -c "import json,sys; print(json.load(sys.stdin)['id'])")
api /api/send "{\"id\":$EID,\"text\":\"hello events\"}" > /dev/null
wait_idle $EID; sleep 0.5
XEV=$(api /api/new "{\"folder\":\"$T/cproj\",\"agent\":\"codex\"}" | python3 -c "import json,sys; print(json.load(sys.stdin)['id'])")
api /api/send "{\"id\":$XEV,\"text\":\"do the task\"}" > /dev/null
wait_appr $XEV; sleep 0.5
kill $EPID 2>/dev/null; wait $EPID 2>/dev/null
ok "events: ready, then the thread working and idle again" "python3 - '$T/events.txt' $EID <<'PY'
import json, sys
ev = [json.loads(l[6:]) for l in open(sys.argv[1]) if l.startswith('data: ')]
me = [e for e in ev if e.get('id') == int(sys.argv[2]) and e['type'] == 'thread']
sys.exit(0 if ev and ev[0]['type'] == 'ready' and any(e['busy'] for e in me) and not me[-1]['busy'] else 1)
PY"
ok "events: the conversation's entries, as they come" "python3 - '$T/events.txt' $EID <<'PY'
import json, sys
ev = [json.loads(l[6:]) for l in open(sys.argv[1]) if l.startswith('data: ')]
txt = ' '.join(e.get('text', '') for e in ev if e['type'] == 'entry' and e['id'] == int(sys.argv[2]))
sys.exit(0 if 'hello events' in txt and 'The port is set' in txt else 1)
PY"
ok "events: an approval, with what it asks" "python3 - '$T/events.txt' $XEV <<'PY'
import json, sys
ev = [json.loads(l[6:]) for l in open(sys.argv[1]) if l.startswith('data: ')]
sys.exit(0 if any(e['type'] == 'approval' and e['id'] == int(sys.argv[2]) and e['text'] for e in ev) else 1)
PY"
api /api/approve "{\"id\":$XEV,\"choice\":2}" > /dev/null

# --- spending: each finished turn recorded, 30 days by agent and project ---
ok "spending: the turns' costs, by day, agent and project" "api /api/spending | python3 -c \"import json,sys,datetime; s=json.load(sys.stdin); d=s['days']; sys.exit(0 if s['total']>0 and s['agents'].get('Claude',0)>0 and len(d)==30 and d[-1]['date']==datetime.date.today().isoformat() and d[-1]['agents'].get('Claude',0)>0 and 'proj' in s['projects'] else 1)\""

# --- the terminal client, c3, against the same server ---
C3="./$B/c3"; export C3_SERVER="http://127.0.0.1:$PORT/?t=$TOK"
ok "c3 list names the agents" "$C3 list | grep -q Grok"
CID=$($C3 new "$T/proj")
ok "c3 new: a thread" "[ -n '$CID' ]"
$C3 send "$CID" "hello from the terminal" < /dev/null > "$T/c3send.txt"; RC=$?
ok "c3 send: the reply streamed, and it ended" "[ $RC = 0 ] && grep -q 'The port is set' '$T/c3send.txt'"
ok "c3 show: the conversation" "$C3 show $CID | grep -q 'hello from the terminal'"
XID=$($C3 new "$T/cproj" --agent codex)
$C3 send "$XID" "do the task" < /dev/null > "$T/c3x.txt"; RC=$?
ok "an approval, with no one at a terminal: c3 stops with 3 and says what" "[ $RC = 3 ] && grep -q 'needs approval' '$T/c3x.txt'"
$C3 approve "$XID" yes
$C3 watch "$XID" < /dev/null > /dev/null; RC2=$?
[ $RC2 = 3 ] && $C3 approve "$XID" yes   # the stand-in Codex asks twice
$C3 watch "$XID" < /dev/null > "$T/c3w.txt"; RC3=$?
ok "c3 approve, c3 watch: the turn finished" "[ $RC3 = 0 ]"
HOME="$T" $C3 connect "$C3_SERVER" > /dev/null
ok "c3 connect saved the link, private, and it's used" "[ \"\$(stat -c %a '$T/.config/c3code/client.json')\" = 600 ] && C3_SERVER= HOME='$T' $C3 list | grep -q Grok"
unset C3_SERVER

# --- races on the server (work/race_core, worktrees from git/git_core): two attempts, the judge's pick, the winner merged ---
kill -TERM $SPID; wait $SPID 2>/dev/null
printf 'WINNER: 2\nIt adds the file cleanly; attempt 1 is the same but slower.' > "$T/judge_reply.txt"
mkdir -p "$T/bin" && printf '#!/bin/sh\n# a stand-in GitHub CLI: "pr create" prints the new pull request\necho "https://github.com/o/r/pull/7"\n' > "$T/bin/gh" && chmod +x "$T/bin/gh"
export PATH="$T/bin:$PATH"   # the server finds it (pl_find_program)
export FAKE_REPLY_FILE="$T/judge_reply.txt"; start; unset FAKE_REPLY_FILE
mkdir -p "$T/race/app" && (cd "$T/race/app" && git init -q -b main && git config user.email t@t && git config user.name T && echo v0 > a.txt && printf 'fake_*\n' > .gitignore && git add -A && git commit -qm init)
RB=$(api /api/new "{\"folder\":\"$T/race/app\"}" | python3 -c "import json,sys; print(json.load(sys.stdin)['id'])")
ok "races: one agent isn't a race" "api /api/races '{\"id\":$RB,\"task\":\"touch a file\",\"agents\":[\"claude\"]}' | grep -q 'two agents or more'"
RID=$(api /api/races "{\"id\":$RB,\"task\":\"touch a file\",\"agents\":[\"claude\",\"claude\"]}" | python3 -c "import json,sys; print(json.load(sys.stdin)['id'])")
# race 'EXPR': EXPR evaluated on this race's JSON (r), printed
race() { api /api/races > "$T/races.json"; python3 -c "import json,sys; r=[x for x in json.load(open(sys.argv[1]))['races'] if x['id']==$RID][0]; print(eval(sys.argv[2]))" "$T/races.json" "$1"; }
wait_race() { for i in $(seq 1 80); do [ "$(race "$1")" = True ] && return 0; sleep 0.25; done; return 1; }
wait_race "all(a['state']=='done' for a in r['attempts'])"; NA=$(race "len(r['attempts'])"); FILES=$(race "[a['files'] for a in r['attempts']]")
ok "races: two attempts, each in its own worktree, both done" "[ '$NA' = 2 ] && [ -d '$T/race/app.worktrees/race-$RID-claude' ] && [ -d '$T/race/app.worktrees/race-$RID-claude-2' ]"
ok "races: each attempt's change counted (new files too)" "[ '$FILES' = '[1, 1]' ]"
ok "races: the attempts are threads, named as the desktop names them" "api /api/threads | grep -q 'Race $RID (Claude): touch a file'"
api /api/races/judge "{\"race\":$RID}" > /dev/null
wait_race "r['winner'] == 1"; A0=$(race "r['attempts'][0]['thread']")
ok "races: the judge picks #2, and says so in each attempt" "[ \"\$(race \"r['winner']\")\" = 1 ] && api '/api/thread?id=$A0' | grep -q 'Race judge picks #2 (Claude)'"
ok "races: the judge is a helper, not one of your threads" "! api /api/threads | grep -q 'judge'"
api /api/races/pick "{\"race\":$RID,\"attempt\":1,\"discard_others\":true}" > "$T/pick.json"; STATES=$(race "[a['state'] for a in r['attempts']]")
ok "races: the winner committed and merged into main; the others discarded" "grep -q 'Merged c3/race-$RID-claude-2 into main' '$T/pick.json' && [ -f '$T/race/app/touched.txt' ] && [ ! -d '$T/race/app.worktrees/race-$RID-claude' ] && [ ! -d '$T/race/app.worktrees/race-$RID-claude-2' ] && (cd '$T/race/app' && git log -2 --format=%s | grep -q 'Claude: touch a file')"
ok "races: merged and discarded, as the list says" "[ \"$STATES\" = \"['discarded', 'merged']\" ]"

# --- the board on the server (work/board_core, roadmap 3g-2): the backlog, moving cards, a task batch ---
mkdir -p "$T/board/app" "$T/board/plain" && (cd "$T/board/app" && git init -q -b main && git config user.email t@t && git config user.name T && echo v0 > a.txt && printf 'fake_*\n' > .gitignore && git add -A && git commit -qm init)
BP="$T/board/app"
# board 'EXPR' [project]: EXPR on the board's JSON (j; cards c), printed
board() { api "/api/board?project=${2:-$BP}" > "$T/board.json"; python3 -c "import json,sys; j=json.load(open(sys.argv[1])); c=j['cards']; print(eval(sys.argv[2]))" "$T/board.json" "$1"; }
api /api/backlog "{\"text\":\"touch a file\",\"folder\":\"$BP\"}" > /dev/null
api /api/backlog "{\"text\":\"spare\",\"folder\":\"$BP\"}" > /dev/null
api /api/backlog/edit '{"index":1,"text":"spare, better"}' > /dev/null
ok "board: backlog cards added and edited, in their project" "[ \"\$(board \"[(x['kind'], x['col'], x['text']) for x in c]\")\" = \"[('backlog', 0, 'touch a file'), ('backlog', 0, 'spare, better')]\" ] && [ \"\$(board 'len(c)' '$T/board/plain')\" = 0 ]"
api /api/backlog/remove '{"index":1}' > /dev/null
ok "board: a backlog card removed" "[ \"\$(board 'len(c)')\" = 1 ]"
ok "board: a backlog card can't go to Done (the desktop's words)" "api /api/board/move '{\"kind\":\"backlog\",\"index\":0,\"col\":\"Done\"}' | grep -q 'Drag a backlog card to Queued or Working to start it'"
BT=$(api /api/board/move '{"kind":"backlog","index":0,"col":"Working","agent":"claude"}' | python3 -c "import json,sys; print(json.load(sys.stdin).get('thread', 0))")
wait_idle "$BT"
ok "board: started, it's a thread in its own worktree; off the backlog" "[ '$BT' -gt 0 ] && [ \"\$(board \"[(x['kind'], x.get('branch','')) for x in c]\")\" = \"[('thread', 'c3/touch-a-file')]\" ] && [ -f '$T/board/app.worktrees/touch-a-file/touched.txt' ]"
ok "board: its work done, it waits in Review" "[ \"\$(board \"[x['col'] for x in c if x['kind']=='thread']\")\" = '[4]' ]"
ok "board: Working follows the thread (the desktop's words)" "api /api/board/move '{\"kind\":\"thread\",\"id\":$BT,\"col\":\"working\"}' | grep -q 'Working and Needs you follow the threads themselves'"
api /api/board/move "{\"kind\":\"thread\",\"id\":$BT,\"col\":\"Done\"}" > /dev/null
ok "board: moved to Done" "[ \"\$(board \"[x['col'] for x in c if x['kind']=='thread']\")\" = '[5]' ]"
api /api/batch "{\"folder\":\"$T/board/plain\",\"tasks\":\"- say one\\n- say two\\n- say three\",\"parallel\":1,\"agent\":\"claude\"}" > "$T/batch.json"
ok "batch: started, one at a time; the rest queued on the board" "python3 -c \"import json; j=json.load(open('$T/batch.json')); b=j['batch']; assert b['running']==1 and b['queued']==2 and b['parallel']==1, b\""
batch_over() { for i in $(seq 1 80); do [ "$(board "j['batch']['state']" "$T/board/plain")" = none ] && return 0; sleep 0.25; done; return 1; }
ok "batch: each task ran as its own thread, then it finished" "batch_over && [ \"\$(board \"j['batch']['done']\" '$T/board/plain')\" = 3 ] && [ \"\$(board \"sorted(x['text'] for x in c)\" '$T/board/plain')\" = \"['say one', 'say three', 'say two']\" ]"
ok "batch: no tasks, no batch" "api /api/batch '{\"folder\":\"$T/board/plain\",\"tasks\":\"\"}' | grep -q 'one per line'"

# --- the spec and memory on the server (work/spec_parse, work/memory_rank, roadmap 3h) ---
SP=$(api /api/new "{\"folder\":\"$BP\"}" | python3 -c "import json,sys; print(json.load(sys.stdin)['id'])")
spec() { api "/api/spec?id=$SP" | python3 -c "import json,sys; j=json.load(sys.stdin); print(eval(sys.argv[1]))" "$1"; }
ok "spec: none yet" "[ \"\$(spec 'j[\"exists\"]')\" = False ]"
api /api/spec/create "{\"id\":$SP}" > /dev/null
ok "spec: created from the template, at the repository's top, and said so" "[ -f '$BP/SPEC.md' ] && api '/api/thread?id=$SP' | grep -q 'Created SPEC.md: write the goal'"
printf '# Spec\n\n- [x] one\n- [ ] add the notes\n' > "$BP/SPEC.md"
ok "spec: how far, and the next item" "[ \"\$(spec '(j[\"total\"], j[\"done\"], j[\"next\"])')\" = \"(2, 1, 'add the notes')\" ]"
api /api/spec/next "{\"id\":$SP}" > /dev/null; wait_idle "$SP"
ok "spec: the next item sent, as the desktop asks it" "api '/api/thread?id=$SP' | grep -q 'Work on the next item of the project spec (SPEC.md at the repository' && api '/api/thread?id=$SP' | grep -q 'add the notes'"
SL=$(api /api/new "{\"folder\":\"$BP\"}" | python3 -c "import json,sys; print(json.load(sys.stdin)['id'])")
api /api/loops "{\"id\":$SL,\"spec\":true}" > /dev/null
printf '# Spec\n\n- [x] one\n- [x] add the notes\n' > "$BP/SPEC.md"
spec_loop_done() { for i in $(seq 1 80); do api "/api/thread?id=$SL" | grep -q 'every spec item is done' && return 0; sleep 0.25; done; return 1; }
ok "spec loop: one item per iteration; done when every item is ticked" "spec_loop_done && api '/api/thread?id=$SL' | grep -q 'Working through the spec: one item per iteration'"
ok "spec loop: nothing left, no loop" "api /api/loops '{\"id\":$SL,\"spec\":true}' | grep -q 'Every spec item is done already'"
MQ=$(api /api/new "{\"folder\":\"$BP\"}" | python3 -c "import json,sys; print(json.load(sys.stdin)['id'])")
api /api/send "{\"id\":$MQ,\"text\":\"touch file\"}" > /dev/null; wait_idle "$MQ"
ok "memory: after the first turn, a related earlier thread in the project is suggested" "api '/api/thread?id=$MQ' | grep -q 'Related earlier thread: ...touch a file' && api '/api/thread?id=$MQ' | grep -q '\"related\"'"
api /api/memory/search "{\"id\":$SP,\"query\":\"touch file\"}" > "$T/mem.json"
ok "memory: a search lists the matches, best first, in the thread" "grep -q '\"title\":\"touch a file\"' '$T/mem.json' && api '/api/thread?id=$SP' | grep -q 'Earlier threads in this project about \\\\\"touch file\\\\\":'"
api /api/memory/give "{\"id\":$SP}" > /dev/null; wait_idle "$SP"
ok "memory: the agent given what the best match found" "api '/api/thread?id=$SP' | grep -q 'For context: an earlier thread in this project'"

# --- committing, pushing, a pull request on the server (git/git_core's flow, roadmap 3i) ---
mkdir -p "$T/flow" && git init -q --bare "$T/flow/remote.git" && mkdir "$T/flow/app" && (cd "$T/flow/app" && git init -q -b main && git config user.email t@t && git config user.name T && printf 'fake_*\n' > .gitignore && echo v0 > a.txt && git add -A && git commit -qm init && git remote add origin "$T/flow/remote.git" && git push -q -u origin main 2>/dev/null)
FT=$(api /api/new "{\"folder\":\"$T/flow/app\"}" | python3 -c "import json,sys; print(json.load(sys.stdin)['id'])")
echo new > "$T/flow/app/b.txt"
ok "commit: the message's first draft (the files, +/-; new ones)" "api '/api/commit/draft?id=$FT' | python3 -c \"import json,sys; m=json.load(sys.stdin)['message']; assert m.startswith('Update files\\\\n\\\\n') and '- b.txt (new)' in m, m\""
flow_said() { for i in $(seq 1 80); do api "/api/thread?id=$FT" | grep -q "$1" && return 0; sleep 0.25; done; return 1; }
api /api/commit "{\"id\":$FT,\"action\":\"commit\",\"before_commit\":\"echo checking; exit 3\"}" > /dev/null
ok "commit: the project's pre-commit check must pass" "flow_said 'Not committed: the pre-commit check .echo checking; exit 3. failed (exit 3)' && (cd '$T/flow/app' && [ \"\$(git log --format=%s | wc -l)\" = 1 ])"
api /api/commit "{\"id\":$FT,\"action\":\"push\",\"message\":\"Add b\"}" > /dev/null
ok "commit and push: committed, pushed to its remote" "flow_said 'Committed ' && flow_said ', pushed' && [ \"\$(git --git-dir='$T/flow/remote.git' log -1 --format=%s main)\" = 'Add b' ]"
ok "commit: nothing to commit, said so" "api /api/commit '{\"id\":$FT,\"action\":\"commit\"}' | grep -q 'Nothing to commit'"
api /api/commit "{\"id\":$FT,\"action\":\"pr\"}" > /dev/null
ok "a pull request: the branch was ready (nothing to commit), pushed, opened with the GitHub CLI" "flow_said 'Branch ready, pushed, pull request opened' && flow_said 'The pull request: https://github.com/o/r/pull/7'"

# --- plugins on the server (work/plugins_core, roadmap 3j): <data>/plugins, trust asked once, the output into the thread ---
mkdir -p "$T/data/plugins/hello" "$T/data/plugins/broken"
cat > "$T/data/plugins/hello/plugin.json" <<'PJ'
{"name":"Hello","version":"1.0","commands":[
 {"title":"Say where","run":"echo \"folder=$C3_THREAD_FOLDER title=$C3_THREAD_TITLE agent=$C3_AGENT\"","when":"thread"},
 {"title":"Ask the agent","run":"echo \"Please review the work in $C3_THREAD_TITLE\"","output":"send","when":"thread"},
 {"title":"Fails","run":"echo nope; exit 5","when":"thread"}]}
PJ
echo '{"name": "Broken", "commands": [' > "$T/data/plugins/broken/plugin.json"
api /api/plugins/reload '{}' > "$T/plugins.json"
ok "plugins: loaded from the data folder; a broken one listed with why, not fatal" "python3 -c \"import json; j=json.load(open('$T/plugins.json')); p={x['name']:x for x in j['plugins']}; assert p['Hello']['ok'] and len(p['Hello']['commands'])==3 and not p['Hello']['trusted'] and not p['broken']['ok'] and p['broken']['error'], p\""
PT=$(api /api/new "{\"folder\":\"$T/flow/app\"}" | python3 -c "import json,sys; print(json.load(sys.stdin)['id'])")
ok "plugins: the first run asks for trust (what it runs, where)" "api /api/plugins/run '{\"id\":$PT,\"plugin\":\"Hello\",\"command\":0}' | grep -q 'needs_trust' && api /api/plugins/run '{\"id\":$PT,\"plugin\":\"Hello\",\"command\":0}' | grep -q 'It runs this on the computer running c3code-server'"
api /api/plugins/run "{\"id\":$PT,\"plugin\":\"Hello\",\"command\":0,\"trust\":true}" > /dev/null
plug_said() { for i in $(seq 1 60); do api "/api/thread?id=$PT" | grep -q "$1" && return 0; sleep 0.25; done; return 1; }
ok "plugins: trusted, it ran with the thread's details; its output in the thread" "plug_said 'Say where:' && plug_said 'folder=$T/flow/app title=New thread agent=Claude'"
api /api/plugins/run "{\"id\":$PT,\"plugin\":\"Hello\",\"command\":1}" > "$T/run2.json"
ok "plugins: the same plugin's next command runs without asking; its output to the agent" "grep -q 'Running' '$T/run2.json' && plug_said 'Please review the work in New thread'"
api /api/plugins/run "{\"id\":$PT,\"plugin\":\"Hello\",\"command\":2}" > /dev/null
ok "plugins: a failing command, said with its exit code and output" "plug_said 'Fails..* failed (exit code 5)'"
ok "plugins: the trust is kept, for this manifest" "python3 -c \"import json; j=json.load(open('$T/data/index.json')); assert len(j.get('plugin_trust',''))==64\""
echo ' ' >> "$T/data/plugins/hello/plugin.json"; api /api/plugins/reload '{}' > /dev/null
ok "plugins: a changed plugin asks again" "api /api/plugins/run '{\"id\":$PT,\"plugin\":\"Hello\",\"command\":0}' | grep -q 'needs_trust'"

# --- the team server (work/share_core, roadmap 15a): people, each thread's sharing, comments, who did what ---
as() { local tk="$1"; shift; curl -s -H "Authorization: Bearer $tk" ${2:+-d "$2"} "http://127.0.0.1:$PORT$1"; }
TA=$(api /api/people/add '{"name":"Ana"}' | python3 -c "import json,sys; print(json.load(sys.stdin)['token'])")
ok "traces: only the owner sees them or turns them off" "as $TA /api/traces | grep -q owner && as $TA /api/traces '{\"record\":false}' | grep -q owner && api /api/traces | grep -q '\"record\":true'"
TB=$(api /api/people/add '{"name":"Bo"}' | python3 -c "import json,sys; print(json.load(sys.stdin)['token'])")
ok "people: added by the server's owner, a token each; names are unique" "[ \${#TA} = 32 ] && [ \${#TB} = 32 ] && api /api/people/add '{\"name\":\"ana\"}' | grep -q 'has that name' && api /api/people | grep -q '\"Ana\",\"Bo\"'"
ok "people: who you are here" "as $TA /api/me | grep -q '\"name\":\"Ana\",\"admin\":false' && api /api/me | grep -q '\"admin\":true'"
SH=$(api /api/new "{\"folder\":\"$T/flow/app\"}" | python3 -c "import json,sys; print(json.load(sys.stdin)['id'])")
api /api/send "{\"id\":$SH,\"text\":\"secret plans\"}" > /dev/null; wait_idle "$SH"
ok "sharing: a thread is private by default: not listed, not there for others" "! as $TA /api/threads | grep -q '\"id\":$SH,' && as $TA '/api/thread?id=$SH' | grep -q 'no such thread' && as $TA /api/send '{\"id\":$SH,\"text\":\"x\"}' | grep -q 'no such thread'"
ok "sharing: only its owner shares it" "as $TA /api/share '{\"id\":$SH,\"level\":\"control\"}' | grep -q 'no such thread' && api /api/share '{\"id\":$SH,\"level\":\"watch\"}' | grep -q true"
ok "sharing: shared to watch: listed, readable; comments not allowed, said why" "as $TA /api/threads | grep -q '\"id\":$SH,' && as $TA '/api/thread?id=$SH' | grep -q 'secret plans' && as $TA /api/comment '{\"id\":$SH,\"text\":\"hi\"}' | grep -q 'allowed comments'"
api /api/share "{\"id\":$SH,\"level\":\"comment\"}" > /dev/null
as $TA /api/comment "{\"id\":$SH,\"text\":\"Did you check the tests?\"}" > /dev/null
ok "comments: a teammate's comment, in the thread, with their name" "api '/api/thread?id=$SH' | grep -q 'Ana\*\* (comment): Did you check the tests?' && as $TA '/api/thread?id=$SH' | grep -q 'You\*\* (comment): Did you check'"
ok "sharing: comment isn't control: sending is refused, said why" "as $TA /api/send '{\"id\":$SH,\"text\":\"x\"}' | grep -q 'given the team control'"
api /api/comment/send "{\"id\":$SH}" > /dev/null; wait_idle "$SH"
ok "comments: the owner passes one to the agent, with whose it is" "api '/api/thread?id=$SH' | grep -q 'A comment from Ana on this thread'"
api /api/share "{\"id\":$SH,\"level\":\"control\"}" > /dev/null
as $TA /api/send "{\"id\":$SH,\"text\":\"ana takes a turn\"}" > /dev/null; wait_idle "$SH"
ok "control: a teammate sends; the owner sees who did" "api '/api/thread?id=$SH' | grep -q '\*\*Ana\*\*.n.nana takes a turn' && api /api/share '{\"id\":$SH,\"level\":\"watch\"}' > /dev/null && as $TA /api/share '{\"id\":$SH,\"level\":\"control\"}' | grep -q 'Only the thread.s owner'"
ok "the server's owner only: the board, people, spending" "as $TA /api/board | grep -q 'Only the server.s owner' && as $TA /api/people/add '{\"name\":\"Cy\"}' | grep -q 'Only the server.s owner' && as $TA /api/spending | grep -q 'Only the server.s owner'"
AT=$(as $TA /api/new "{\"folder\":\"$T/flow/app\"}" | python3 -c "import json,sys; print(json.load(sys.stdin)['id'])")
ok "a teammate's own thread: theirs (private to Bo), and the server's owner sees it" "as $TA '/api/thread?id=$AT' | grep -q '\"owner\":\"Ana\"' && as $TB '/api/thread?id=$AT' | grep -q 'no such thread' && api /api/threads | grep -q '\"id\":$AT,'"
CXS=$(api /api/new "{\"folder\":\"$T/cproj\",\"agent\":\"codex\"}" | python3 -c "import json,sys; print(json.load(sys.stdin)['id'])")
api /api/share "{\"id\":$CXS,\"level\":\"comment\"}" > /dev/null
api /api/send "{\"id\":$CXS,\"text\":\"do the task\"}" > /dev/null; wait_appr "$CXS"
ok "approvals: answering them needs approve sharing, said why" "as $TA /api/approve '{\"id\":$CXS,\"choice\":0}' | grep -q 'answer approvals'"
api /api/share "{\"id\":$CXS,\"level\":\"approve\"}" > /dev/null
as $TA /api/approve "{\"id\":$CXS,\"choice\":0}" > /dev/null
ok "approvals: a teammate answers; the owner sees who did" "api '/api/thread?id=$CXS' | grep -q 'Approved (Ana)'"
api /api/share "{\"id\":$SH,\"level\":\"private\"}" > /dev/null
(curl -s -N --max-time 4 -H "Authorization: Bearer $TA" "http://127.0.0.1:$PORT/api/events" > "$T/ana_events.txt" &)
sleep 0.5; api /api/send "{\"id\":$SH,\"text\":\"more secret words\"}" > /dev/null; as $TA /api/send "{\"id\":$AT,\"text\":\"ana in her own thread\"}" > /dev/null; sleep 3.8
ok "live events: only what's shared with you (a private thread's words don't reach the team)" "grep -q 'ana in her own thread' '$T/ana_events.txt' && ! grep -q 'more secret words' '$T/ana_events.txt'"
# --- a desktop's thread on the team server (work/mirror_core, roadmap 15b): pushed, followed, answered, taken over ---
TC=$(api /api/people/add '{"name":"Cy"}' | python3 -c "import json,sys; print(json.load(sys.stdin)['token'])")
MID=$(as $TA /api/mirror/new '{"title":"Fix login","folder":"C:\\\\proj","agent":"claude"}' | python3 -c "import json,sys; print(json.load(sys.stdin)['id'])")
as $TA /api/mirror/push "{\"id\":$MID,\"markdown\":\"**You**\\n\\nfix the login\\n\\nOK, fixing it.\",\"busy\":true,\"approval\":\"Run npm test?\"}" > /dev/null
ok "a desktop's thread: private until shared, like any" "as $TC '/api/thread?id=$MID' | grep -q 'no such thread'"
as $TA /api/share "{\"id\":$MID,\"level\":\"approve\"}" > /dev/null
as $TC "/api/thread?id=$MID" > "$T/mirror.json"
ok "a desktop's thread: the team follows its conversation, whether it works, the approval it waits for" "python3 -c \"import json; j=json.load(open('$T/mirror.json')); assert 'fix the login' in j['markdown'] and j['busy'] and j['approval']['text']=='Run npm test?' and j['owner']=='Ana' and j['mirror'], j\""
as $TC /api/comment "{\"id\":$MID,\"text\":\"careful with the tokens\"}" > /dev/null
as $TC /api/approve "{\"id\":$MID,\"choice\":0}" > /dev/null
ok "a desktop's thread: a comment and an answer show at once, before the desktop has them" "as $TC '/api/thread?id=$MID' | grep -q 'careful with the tokens' && ! as $TC '/api/thread?id=$MID' | grep -q '\"approval\"'"
ok "a desktop's thread: only its owner pulls (a teammate can't empty its queue)" "as $TC '/api/mirror/pull?id=$MID' | grep -q 'Only the thread.s owner'"
as $TA "/api/mirror/pull?id=$MID" > "$T/pull.json"
ok "the desktop pulls what the team did: the comment, the answer and who; once" "python3 -c \"import json; j=json.load(open('$T/pull.json')); assert j['notes']==[{'kind':'comment','who':'Cy','text':'careful with the tokens'}] and j['answer']=={'choice':0,'who':'Cy'}, j\" && as $TA '/api/mirror/pull?id=$MID' | grep -q '\"notes\":\\[\\]'"
ok "a desktop's thread: sending needs control" "as $TC /api/send '{\"id\":$MID,\"text\":\"again\"}' | grep -q 'given the team control'"
as $TA /api/share "{\"id\":$MID,\"level\":\"control\"}" > /dev/null
as $TC /api/send "{\"id\":$MID,\"text\":\"run the tests again\"}" > /dev/null
ok "with control: a teammate's message goes to the desktop to send" "as $TA '/api/mirror/pull?id=$MID' | grep -q '\"kind\":\"send\",\"who\":\"Cy\",\"text\":\"run the tests again\"'"
ok "a desktop's thread: what only an agent here could do is refused, said why" "as $TC /api/loops '{\"id\":$MID,\"goal\":\"x\"}' | grep -q 'a desktop.s thread' && as $TC /api/comment/send '{\"id\":$MID}' | grep -q 'a desktop.s thread'"
NT=$(as $TC /api/takeover "{\"id\":$MID,\"folder\":\"$T/flow/app\"}" | python3 -c "import json,sys; print(json.load(sys.stdin)['id'])")
wait_idle "$NT"
ok "take over: a thread of Cy's here, started from the conversation so far" "as $TC '/api/thread?id=$NT' | grep -q 'continuing a thread Ana started on their desktop' && as $TC '/api/thread?id=$NT' | grep -q '\"owner\":\"Cy\"' && as $TC '/api/thread?id=$NT' | grep -q 'fix the login'"
ok "take over: the desktop is told who, and where it goes on" "as $TA '/api/mirror/pull?id=$MID' | grep -q '\"takeover\":{\"who\":\"Cy\",\"thread\":$NT}'"
# --- team packs on the server (work/pack_core, roadmap 16b): the owner's; fetched, seen, accepted; in use; updated ---
mkdir -p "$T/packsrc/plugins/hello" && (cd "$T/packsrc" && git init -q -b main && git config user.email t@t && git config user.name T \
  && printf '{"name":"Acme","version":"1.0.0","description":"How Acme works"}' > pack.json && printf -- '- Write tests first.\n' > AGENTS.md \
  && printf '{"name":"Hello","commands":[{"title":"Say hello from the pack","run":"echo pack plugin ran","when":"thread"}]}' > plugins/hello/plugin.json \
  && printf '{"mcpServers":{"wiki":{"command":"wiki-mcp"}}}' > mcp.json && git add -A && git commit -qm v1)
ok "packs: the server's owner's" "as $TA /api/packs | grep -q 'Only the server.s owner'"
api /api/packs/fetch "{\"source\":\"$T/packsrc\"}" > "$T/pk1.json"
ok "packs: fetched, what it brings shown before it's added" "grep -q \"Acme 1.0.0 brings: the team's rules (AGENTS.md), 1 plugin and 1 MCP server.\" '$T/pk1.json' && grep -q '\"description\":\"How Acme works\"' '$T/pk1.json' && grep -q '\"packs\":\\[\\]' '$T/pk1.json'"
api /api/packs/reject '{}' > /dev/null
ok "packs: not added, gone" "! api /api/packs | grep -q pending && [ -z \"\$(ls '$T/data/packs')\" ]"
api /api/packs/fetch "{\"source\":\"$T/packsrc\"}" > /dev/null
ok "packs: accepted, kept, said" "api /api/packs/accept '{}' | grep -q 'Team pack added: Acme 1.0.0' && [ -f '$T/data/packs/acme/pack.json' ] && api /api/packs | grep -q '\"name\":\"Acme\",\"version\":\"1.0.0\"'"
ok "packs: the same one twice, refused" "api /api/packs/fetch '{\"source\":\"$T/packsrc\"}' | grep -q 'added already'"
ok "packs: not a pack, said why" "api /api/packs/fetch '{\"source\":\"$T/flow/remote.git\"}' | grep -q \"It isn't a team pack\""
ok "packs: its plugin is in use (from its folder)" "api /api/plugins | grep -q 'Say hello from the pack'"
PKT=$(api /api/new "{\"folder\":\"$T/flow/app\"}" | python3 -c "import json,sys; print(json.load(sys.stdin)['id'])")
api /api/packs/rules "{\"id\":$PKT}" > /dev/null
ok "packs: its rules in the thread's project (AGENTS.md, CLAUDE.md importing it), said in the thread" "grep -q 'c3code team pack: Acme (1.0.0)' '$T/flow/app/AGENTS.md' && grep -q 'Write tests first' '$T/flow/app/AGENTS.md' && grep -q '@AGENTS.md' '$T/flow/app/CLAUDE.md' && api '/api/thread?id=$PKT' | grep -q 'team pack.s rules are in this project'"
api /api/send "{\"id\":$PKT,\"text\":\"hello\"}" > /dev/null; wait_idle "$PKT"
ok "packs: its MCP servers reach the agent (with the project's)" "grep -q -- '--mcp-config' '$T/flow/app/fake_claude_args.txt' && grep -l 'wiki-mcp' $T/data/mcp-*.json > /dev/null"
(cd "$T/packsrc" && printf '{"name":"Acme","version":"1.1.0"}' > pack.json && printf -- '- Write tests first.\n- Small commits.\n' > AGENTS.md && git commit -qam v1.1)
api /api/packs/update '{}' > /dev/null
packs_updated() { for i in $(seq 1 60); do api /api/packs | grep -q 'Acme 1.0.0 \xE2\x86\x92 1.1.0\|Acme 1.0.0 → 1.1.0' && return 0; sleep 0.25; done; return 1; }
ok "packs: a newer version, fetched and applied (the project's rules too), said" "packs_updated && grep -q 'Small commits' '$T/flow/app/AGENTS.md' && grep -q '(1.1.0)' '$T/flow/app/AGENTS.md'"
api /api/packs/remove '{"name":"Acme"}' > /dev/null
ok "packs: removed: its rules out of the project, its folder and plugin gone" "! grep -q 'team pack: Acme' '$T/flow/app/AGENTS.md' && [ ! -d '$T/data/packs/acme' ] && ! api /api/plugins | grep -q 'Say hello from the pack'"
# --- handoffs (work/handoff_core, roadmap 17): a helper writes the four parts; the thread and its commits linked; who may read ---
printf '## What was done\nThe login is fixed in auth.c.\n\n## Decisions\nKept the old tokens.\n\n## Open questions\nNone.\n\n## Next steps\n1. Ship it.\n' > "$T/judge_reply.txt"
HO=$(api /api/new "{\"folder\":\"$T/flow/app\"}" | python3 -c "import json,sys; print(json.load(sys.stdin)['id'])")
ok "handoffs: an empty thread has nothing to hand off, said" "api /api/handoff '{\"id\":$HO}' | grep -q 'Nothing to hand off yet'"
api /api/send "{\"id\":$HO,\"text\":\"fix the login\"}" > /dev/null; wait_idle "$HO"
(cd "$T/flow/app" && git -c user.name=t -c user.email=t@t commit --allow-empty -qm 'Fix the login cookie')
ok "handoffs: asked for, it's being written" "api /api/handoff '{\"id\":$HO,\"for\":\"Bo\"}' | grep -q '\"writing\":true'"
ho_ready() { for i in $(seq 1 60); do api /api/handoffs | grep -q "\"for\":\"$1\"" && return 0; sleep 0.25; done; return 1; }
ho_ready Bo
HID=$(api /api/handoffs | python3 -c "import json,sys; print([h['id'] for h in json.load(sys.stdin)['handoffs'] if h['for']=='Bo'][0])")
api "/api/handoffs/get?h=$HID" | python3 -c "import json,sys; print(json.load(sys.stdin)['markdown'])" > "$T/handoff.md"
ok "handoffs: the four parts, from the thread's owner to Bo, the thread linked on this server, its commit" "grep -q '^# Handoff: ' '$T/handoff.md' && grep -q '^\*From owner to Bo' '$T/handoff.md' && grep -q 'Kept the old tokens.' '$T/handoff.md' && grep -q '1. Ship it.' '$T/handoff.md' && grep -q '(http://127.0.0.1:$PORT/?t=$HO) (thread $HO)' '$T/handoff.md' && grep -q 'Fix the login cookie' '$T/handoff.md' && ls '$T/data/handoffs/' | grep -q -- '-for-bo.md'"
ok "handoffs: said in the thread; the writer is a helper, not one of your threads" "api '/api/thread?id=$HO' | grep -q 'owner wrote a handoff for Bo' && ! api /api/threads | grep -q 'Handoff of thread'"
ok "handoffs: who may read one: who it's for, yes; someone the thread isn't shared with, no" "as $TB /api/handoffs | grep -q '\"id\":$HID,' && as $TB '/api/handoffs/get?h=$HID' | grep -q 'Kept the old tokens' && ! as $TC /api/handoffs | grep -q '\"id\":$HID,' && as $TC '/api/handoffs/get?h=$HID' | grep -q 'no such handoff'"
ok "handoffs: writing one of a thread you can't comment on, refused" "as $TC /api/handoff '{\"id\":$HO}' | grep -q 'no such thread'"
H2=$(as $TA /api/handoffs/add "{\"title\":\"Fix login\",\"for\":\"Cy\",\"markdown\":\"# Handoff: Fix login\\n\\nfrom the desktop\",\"mirror\":$MID}" | python3 -c "import json,sys; print(json.load(sys.stdin)['h'])")
ok "handoffs: one written on a desktop, sent for the team, said on its mirror" "as $TC '/api/handoffs/get?h=$H2' | grep -q 'from the desktop' && api '/api/thread?id=$MID' | grep -q 'Ana wrote a handoff for Cy'"
ok "handoffs: only its author (or the server's owner) takes one out" "as $TC /api/handoffs/remove '{\"h\":$H2}' | grep -q 'Only its author' && as $TA /api/handoffs/remove '{\"h\":$H2}' | grep -q true && ! as $TC /api/handoffs | grep -q '\"id\":$H2,'"
api /api/people/remove '{"name":"Bo"}' > /dev/null
ok "people: removed, their token stops working" "as $TB /api/me | grep -q 'wrong or missing access token'"
kill -TERM $SPID; wait $SPID 2>/dev/null
python3 - "$T/data/index.json" <<'PY'
import json,sys; p=sys.argv[1]; j=json.load(open(p))
j["batch"]={"folder":"/nowhere","provider":0,"agent":"claude","parallel":1,"worktrees":False,"tasks":[{"text":"later one","state":0,"thread":""},{"text":"was running","state":1,"thread":"x"}]}
j["backlog"]=[{"text":"kept","folder":sys.argv[1].rsplit('/data/',1)[0]+"/board/app"}]
json.dump(j,open(p,"w"))
PY
start
ok "board: after a restart the stage, the backlog and a held batch come back" "[ \"\$(board \"(sorted((x['kind'], x['col']) for x in c if x['kind'] == 'backlog'), [x['col'] for x in c if x.get('branch') == 'c3/touch-a-file'])\")\" = \"([('backlog', 0)], [5])\" ] && [ \"\$(board \"j['batch']['state']\" '')\" = held ] && grep -q 'a task batch was interrupted: 1 task still queued' '$T/out.txt'"
ok "handoffs: kept after a restart" "api /api/handoffs | grep -q '\"for\":\"Bo\"' && api '/api/handoffs/get?h=$HID' | grep -q 'Kept the old tokens'"
api /api/batch/stop '{}' > /dev/null
ok "batch: stopped, nothing more starts" "[ \"\$(board \"j['batch']['state']\" '')\" = none ]"
kill -TERM $SPID; wait $SPID 2>/dev/null
# --- agent teams (work/team_core, roadmap 18b): the planner's plan; Claude's core, then Codex's tests from its work; merged ---
mkdir -p "$T/team"; (cd "$T/team" && git init -q -b main && git config user.name t && git config user.email t@t && printf 'fake_*\n' > .gitignore && echo start > README.md && git add -A && git commit -qm init)
printf 'The plan:\n\n## core: Write the core\nagent: claude\nafter: -\nWrite it.\n\n## tests: Test the core\nagent: codex\nafter: core\nTest it.\n' > "$T/team_plan.txt"
export FAKE_WRITE=1 FAKE_REPLY_FILE="$T/team_plan.txt"; start; unset FAKE_WRITE FAKE_REPLY_FILE
ok "teams: the owner's (a teammate is refused); no git repository, refused with why" "as $TA /api/team | grep -q 'owner' && api /api/team/plan '{\"folder\":\"$T\",\"goal\":\"x\"}' | grep -q 'needs a git repository'"
api /api/team/plan "{\"folder\":\"$T/team\",\"goal\":\"Split the work\"}" > /dev/null
for i in $(seq 1 60); do api /api/team | grep -q '"planning":false' && break; sleep 0.25; done
ok "teams: the planner's plan, the plan alone (its words around it gone)" "api /api/team | python3 -c \"import json,sys; p=json.load(sys.stdin)['plan']; sys.exit(0 if p['text'].startswith('## core: Write the core\\nagent: claude') and 'after: core' in p['text'] and p['goal']=='Split the work' else 1)\""
ok "teams: a plan that doesn't hold, refused with why" "api /api/team/start '{\"plan\":\"## a: x\\nafter: b\\n\"}' | grep -q 'isn.t in the plan'"
api /api/team/start '{"parallel":2}' > /dev/null
for i in $(seq 1 120); do api /api/team | grep -q '"status":"finished"' && break; sleep 0.25; done
api /api/team > "$T/team.json"
ok "teams: both landed and merged into the project, each task a commit" "ls '$T/team/' | grep -q '^work_claude_' && ls '$T/team/' | grep -q '^work_codex_' && (cd '$T/team' && git log --format=%s | grep -q 'Write the core' && git log --format=%s | grep -q 'Test the core') && grep -q '2 of 2 tasks landed' '$T/team.json'"
ok "teams: the graph, each task with its agent and what it waited for" "python3 -c \"import json; g=json.load(open('$T/team.json'))['team']['graph']; import sys; sys.exit(0 if 'core [claude] Write the core: done' in g and 'tests [codex] Test the core (after core): done' in g else 1)\""
TT=$(python3 -c "import json; print([t['thread'] for t in json.load(open('$T/team.json'))['team']['tasks'] if t['key']=='tests'][0])")
api "/api/thread?id=$TT" > "$T/team_tests.json"
ok "teams: tests started from core's work; its thread is Codex's; the worktrees went" "grep -qF 'already in this folder: \\\"core\\\"' '$T/team_tests.json' && grep -q 'Wrote my part.' '$T/team_tests.json' && ! ls '$T/team.worktrees/' 2>/dev/null | grep -q team-"
ok "teams: discarded, it's gone" "api /api/team/discard '{}' > /dev/null && ! api /api/team | grep -q '\"team\"'"
printf 'WINNER: 2\nCodex kept it smaller.\n' > "$T/team_plan.txt"   # (the judge's answer, and the tasks')
api /api/team/plan "{\"folder\":\"$T/team\",\"goal\":\"Fix the bug\",\"plan\":\"## fix: Fix the bug\\nagent: claude, codex\\nFix it.\\n\\n## notes: Note it\\nafter: fix\\n\"}" > /dev/null
api /api/team/start '{}' > /dev/null
for i in $(seq 1 160); do api /api/team | grep -q '"status":"finished"' && break; sleep 0.25; done
api /api/team > "$T/race.json"
ok "teams: a race step: each agent tried it, the judge picked Codex's, it landed; what waited for it started from it" "python3 -c \"import json,sys; t=json.load(open('$T/race.json'))['team']; f=t['tasks'][0]; sys.exit(0 if f['state']=='done' and f['winner']==1 and 'codex won: Codex kept it smaller.' in f['note'] and [a['agent'] for a in f['attempts']]==['claude','codex'] and t['tasks'][1]['state']=='done' else 1)\""
ok "teams: the race step's winner merged into the project, the other attempt's work didn't" "test \$(ls '$T/team/' | grep -c '^work_codex_') = 2 && test \$(ls '$T/team/' | grep -c '^work_claude_') = 2 && api /api/threads | grep -q 'fix (codex): Fix the bug'"
# --- goals (work/goal_core, roadmap 19b): a goal in its own worktree; its journal; the definition of done after each turn; checkpoints; the report; going back; after a restart ---
mkdir -p "$T/goalp/.c3code"; (cd "$T/goalp" && git init -q -b main && git config user.name t && git config user.email t@t && printf 'fake_*\n' > .gitignore && printf '{"checks":[{"name":"two-turns","run":"test $(ls work_claude_*.txt | wc -l) -ge 2"}]}\n' > .c3code/done.json && git add -A && git commit -qm init)
printf 'Worked on it.\nPROGRESS: wrote a part of the importer\nMILESTONE: a part works\nGOAL DONE\n' > "$T/team_plan.txt"   # (every turn's reply)
GB=$(api /api/new "{\"folder\":\"$T/goalp\"}" | python3 -c "import json,sys; print(json.load(sys.stdin)['id'])")
GL=$(api /api/loops "{\"id\":$GB,\"kind\":\"goal\",\"name\":\"Importer\",\"goal\":\"Make the importer handle every format\",\"done_when\":\"every sample imports\"}" | python3 -c "import json,sys; print(json.load(sys.stdin)['id'])")
for i in $(seq 1 120); do api /api/loops | python3 -c "import json,sys; sys.exit(0 if [l for l in json.load(sys.stdin)['loops'] if l['id']==$GL and l['state']=='done'] else 1)" && break; sleep 0.25; done
api /api/loops > "$T/goal.json"
GT=$(python3 -c "import json; print([l['thread'] for l in json.load(open('$T/goal.json'))['loops'] if l['id']==$GL][0])")
api "/api/thread?id=$GT" > "$T/goal_thread.json"
ok "goals: in its own worktree's thread; done after 2 turns (it said GOAL DONE after the first, but the checks failed)" "python3 -c \"import json,sys; l=[l for l in json.load(open('$T/goal.json'))['loops'] if l['id']==$GL][0]; g=l['goal']; sys.exit(0 if l['kind']=='goal' and l['iteration']==2 and l['thread']!=$GB and g['passed']==1 and g['total']==1 and g['milestones']==2 and g['checkpoints']==2 and g['name']=='Importer' else 1)\" && grep -q 'Definition of done: 0 of 1 pass' '$T/goal_thread.json' && grep -q 'Definition of done: 1 of 1 pass' '$T/goal_thread.json' && ls -d '$T/goalp.worktrees/'goal-importer* > /dev/null"
ok "goals: the second turn, a fresh session, carried the journal and what failed" "grep -q 'this is turn 2, in a fresh session' '$T/goal_thread.json' && grep -q '1: wrote a part of the importer' '$T/goal_thread.json' && grep -q 'Checkpoint 2:' '$T/goal_thread.json' && grep -q 'Milestone: a part works' '$T/goal_thread.json'"
ok "goals: the report: done, its milestones and checkpoints" "api '/api/loops/report?loop=$GL' | grep -q '\*\*done\*\* after 2 turns' && api '/api/loops/report?loop=$GL' | grep -q 'a part works (turn 2'"
GW=$(ls -d "$T/goalp.worktrees/"goal-importer* | head -1)
ok "goals: back to checkpoint 1: the second turn's work is gone; said in its thread" "api /api/loops/back '{\"loop\":$GL,\"checkpoint\":1}' | grep -q '\"checkpoints\":1' && test \$(ls '$GW' | grep -c '^work_claude_') = 1 && api '/api/thread?id=$GT' | grep -q 'Back at checkpoint 1'"
mkdir -p "$T/goalr/.c3code"; (cd "$T/goalr" && git init -q -b main && git config user.name t && git config user.email t@t && printf 'fake_*\n' > .gitignore && printf '{"checks":[{"name":"never","run":"false"}]}\n' > .c3code/done.json && git add -A && git commit -qm init)
GB2=$(api /api/new "{\"folder\":\"$T/goalr\"}" | python3 -c "import json,sys; print(json.load(sys.stdin)['id'])")
api /api/loops "{\"id\":$GB2,\"kind\":\"goal\",\"name\":\"Long one\",\"goal\":\"Keep chipping away\",\"max_iterations\":40}" > /dev/null
for i in $(seq 1 80); do api /api/loops | grep -q '"name":"Long one"' && api /api/loops | python3 -c "import json,sys; sys.exit(0 if [l for l in json.load(sys.stdin)['loops'] if l.get('goal',{}).get('name')=='Long one' and l['iteration']>=2] else 1)" && break; sleep 0.25; done
kill -TERM $SPID; wait $SPID 2>/dev/null
export FAKE_WRITE=1 FAKE_REPLY_FILE="$T/team_plan.txt"; start; unset FAKE_WRITE FAKE_REPLY_FILE
sleep 4
ok "goals: after a restart a running goal goes on by itself, in a fresh session, from its journal" "api /api/loops | python3 -c \"import json,sys; l=[l for l in json.load(sys.stdin)['loops'] if l.get('goal',{}).get('name')=='Long one']; sys.exit(0 if l and l[0]['iteration']>=3 and l[0]['state'] in ('working','checking') else 1)\" && api /api/threads | grep -q 'Goal: Long one'"
LID=$(api /api/loops | python3 -c "import json,sys; print([l['id'] for l in json.load(sys.stdin)['loops'] if l.get('goal',{}).get('name')=='Long one'][0])")
LT=$(api /api/loops | python3 -c "import json,sys; print([l['thread'] for l in json.load(sys.stdin)['loops'] if l.get('goal',{}).get('name')=='Long one'][0])")
ok "goals: said in its thread; stopped when asked" "api '/api/thread?id=$LT' | grep -q 'goes on after the restart, in a fresh session' && api /api/loops/stop '{\"loop\":$LID}' | grep -q '\"state\":\"stopped\"'"
# --- local models and the privacy policy (work/local_models, roadmap 20b) ---
OPORT=$((PORT + 37))
python3 -c "
import http.server, json
class H(http.server.BaseHTTPRequestHandler):
    def do_GET(self):
        b = json.dumps({'models': [{'name': 'qwen3-coder:30b'}, {'name': 'gpt-oss:20b'}]}).encode() if self.path == '/api/tags' else b'{}'
        self.send_response(200); self.send_header('Content-Length', str(len(b))); self.end_headers(); self.wfile.write(b)
    def log_message(self, *a): pass
http.server.HTTPServer(('127.0.0.1', $OPORT), H).serve_forever()" > /dev/null 2>&1 &
OLPID=$!
sleep 0.8
mkdir -p "$T/lmp/.c3code" "$T/lmu/.c3code"; (cd "$T/lmp" && git init -q) ; (cd "$T/lmu" && git init -q)
printf '{"models":"local-only"}\n' > "$T/lmp/.c3code/privacy.json"
printf '{"models":"local-only","use":"o/gpt-oss:20b"}\n' > "$T/lmu/.c3code/privacy.json"
ok "local: a teammate can't add an endpoint; the owner can (a bad URL refused, with why)" "as $TA /api/local/add '{\"name\":\"o\",\"kind\":\"ollama\",\"url\":\"http://127.0.0.1:$OPORT\"}' | grep -q 'owner' && api /api/local/add '{\"name\":\"x\",\"url\":\"ftp://x\"}' | grep -q \"isn't a URL\" && api /api/local/add '{\"name\":\"o\",\"kind\":\"ollama\",\"url\":\"http://127.0.0.1:$OPORT/\"}' | grep -q true"
ok "local: the endpoints and what each offers, asked now (a default that isn't running says so)" "api /api/local | python3 -c \"import json,sys; e={x['name']:x for x in json.load(sys.stdin)['endpoints']}; sys.exit(0 if e['o']['models']==['qwen3-coder:30b','gpt-oss:20b'] and e['o']['running'] and e['o']['local'] and 'ollama' in e and 'lmstudio' in e else 1)\""
LP=$(api /api/new "{\"folder\":\"$T/lmp\"}" | python3 -c "import json,sys; print(json.load(sys.stdin)['id'])")
api /api/send "{\"id\":$LP,\"text\":\"hello\"}" > /dev/null; sleep 1
ok "local: a local-only project refuses a cloud model, with what to do; and where you pick one" "api '/api/thread?id=$LP' | grep -q 'keeps it on local models, so claude' && api /api/thread/model '{\"id\":$LP,\"model\":\"opus\"}' | grep -q 'keeps it on local models'"
ok "local: a thread put on one of its models" "api /api/thread/model '{\"id\":$LP,\"local\":\"o\",\"model\":\"qwen3-coder:30b\"}' | grep -q true && api '/api/thread?id=$LP' | grep -q 'now uses qwen3-coder:30b on o'"
api /api/send "{\"id\":$LP,\"text\":\"hello again\"}" > /dev/null; wait_idle "$LP"
ok "local: Claude on it: its Anthropic-compatible endpoint, the model, nothing else sent home" "grep -q 'ANTHROPIC_BASE_URL=http://127.0.0.1:$OPORT' '$T/lmp/fake_env.txt' && grep -q 'ANTHROPIC_MODEL=qwen3-coder:30b' '$T/lmp/fake_env.txt' && grep -q 'CLAUDE_CODE_DISABLE_NONESSENTIAL_TRAFFIC=1' '$T/lmp/fake_env.txt' && grep -q -- '--model qwen3-coder:30b' '$T/lmp/fake_claude_args.txt' && api '/api/thread?id=$LP' | grep -q 'On a local model: qwen3-coder:30b on o'"
LU=$(api /api/new "{\"folder\":\"$T/lmu\"}" | python3 -c "import json,sys; print(json.load(sys.stdin)['id'])")
api /api/send "{\"id\":$LU,\"text\":\"hi\"}" > /dev/null; wait_idle "$LU"
ok "local: a policy that names its model puts a thread on it by itself" "api '/api/thread?id=$LU' | grep -q 'keeps it on local models: gpt-oss:20b on o' && grep -q 'ANTHROPIC_MODEL=gpt-oss:20b' '$T/lmu/fake_env.txt'"
LC=$(api /api/new "{\"folder\":\"$T/lmu\",\"agent\":\"codex\",\"local\":\"o\",\"model\":\"gpt-oss:20b\"}" | python3 -c "import json,sys; print(json.load(sys.stdin)['id'])")
api /api/send "{\"id\":$LC,\"text\":\"hi codex\"}" > /dev/null; sleep 2
ok "local: Codex on one: a provider of its own, in its thread (not -c: roadmap 161)" "grep 'thread/start' '$T/lmu/fake_codex_log.txt' | grep -q '\"model_provider\":\"c3local\"' && grep 'thread/start' '$T/lmu/fake_codex_log.txt' | grep -q '\"base_url\":\"http://127.0.0.1:$OPORT/v1\"' && grep 'thread/start' '$T/lmu/fake_codex_log.txt' | grep -q '\"model\":\"gpt-oss:20b\"' && ! grep -q c3local '$T/lmu/fake_codex_args.txt' && grep -q 'C3_LOCAL_API_KEY=ollama' '$T/lmu/fake_env.txt'"
LG=$(api /api/new "{\"folder\":\"$T/lmp\",\"agent\":\"gemini\"}" | python3 -c "import json,sys; print(json.load(sys.stdin)['id'])")
ok "local: Gemini can't use one, said where you pick" "api /api/thread/model '{\"id\":$LG,\"local\":\"o\"}' | grep -q \"Gemini CLI can't use a local model\""
kill -TERM $SPID; wait $SPID 2>/dev/null
start
ok "local: the endpoints and a thread's local model, kept after a restart" "api /api/local | grep -q '\"name\":\"o\"' && api /api/threads | grep -q '\"local\":\"o\",\"model\":\"qwen3-coder:30b\"'"
kill $OLPID 2>/dev/null
# --- trace export (work/trace_export, roadmap 22b): a stand-in OTLP receiver decoding what it gets as protobuf ---
OTL="$T/otlp.jsonl"
python3 tests/fake_otlp.py 8796 "$OTL" > /dev/null 2>&1 & OTPID=$!
mkdir -p "$T/txp"
sleep 0.8
TXQ() { python3 -c "import json,sys; R=[json.loads(l) for l in open('$OTL')] if __import__('os').path.exists('$OTL') else []; sys.exit(0 if ($1) else 1)"; }
ok "trace export: only the owner sets it" "as $TA /api/trace_export '{\"kind\":\"off\"}' | grep -q owner && as $TA /api/trace_export | grep -q owner"
ok "trace export: a collector for everything (its headers)" "api /api/trace_export '{\"kind\":\"collector\",\"url\":\"http://127.0.0.1:8796/\",\"headers\":\"x-team: s\"}' | grep -q true && api /api/trace_export | grep -q '\"where\":\"the collector at http://127.0.0.1:8796\"'"
ok "trace export: what's missing, said" "api /api/trace_export '{\"kind\":\"langfuse\",\"region\":\"eu\"}' | grep -q 'public key' && api /api/trace_export '{\"kind\":\"langsmith\",\"key_env\":\"NOT_SET_HERE\"}' | grep -q \"isn't set where c3code-server runs\""
if ! command -v secret-tool >/dev/null && ! command -v security >/dev/null; then
ok "trace export: no keyring here: the key isn't kept plain, and what to do is said" "api /api/trace_export '{\"kind\":\"langsmith\",\"key\":\"lsv2_x\"}' | grep -q 'no keyring on this machine' && api /api/trace_export | grep -q 'the collector at'"
fi
ok "trace export: a project of its own on Langfuse, its key from the environment" "api /api/trace_export '{\"folder\":\"$T/txp\",\"kind\":\"langfuse\",\"region\":\"own\",\"url\":\"http://127.0.0.1:8796\",\"public_key\":\"pk-lf-9\",\"key_env\":\"C3_TEST_LF_KEY\"}' | grep -q true && api '/api/trace_export?folder=$T/txp' | grep -q '\"own\":true' && api '/api/trace_export?folder=$T/txp/sub' | grep -q 'Langfuse (your own: http://127.0.0.1:8796)'"
api /api/trace_export/test '{}' > "$T/txt.json"
ok "trace export: the test trace arrived, said plainly" "grep -q '\"ok\":true' '$T/txt.json' && grep -q 'It arrived: the collector at http://127.0.0.1:8796 took the test trace' '$T/txt.json' && TXQ 'any(r[\"spans\"] and r[\"spans\"][0][\"name\"]==\"invoke_agent c3code\" and r[\"headers\"].get(\"x-team\")==\"s\" for r in R)'"
api /api/send '{"id":1,"text":"exported from the server"}' >/dev/null; wait_idle 1 >/dev/null
TXID=$(api /api/new "{\"folder\":\"$T/txp\"}" | python3 -c "import json,sys; print(json.load(sys.stdin)['id'])")
api /api/send "{\"id\":$TXID,\"text\":\"its own place\"}" >/dev/null; wait_idle $TXID >/dev/null
sleep 2.5
ok "trace export: a turn sent on its own, as OTLP protobuf, with its tool step" "TXQ 'any(s[\"name\"]==\"invoke_agent claude\" and s[\"attrs\"].get(\"gen_ai.provider.name\")==\"anthropic\" and r[\"path\"]==\"/v1/traces\" and not r[\"bad\"] and any(x[\"name\"]==\"execute_tool Read\" and x[\"parent\"]==s[\"span_id\"] for x in r[\"spans\"]) for r in R for s in r[\"spans\"])'"
ok "trace export: the project's to Langfuse, Basic auth from the key in the environment, its session" "TXQ 'any(r[\"path\"]==\"/api/public/otel/v1/traces\" and r[\"headers\"].get(\"authorization\")==\"Basic \"+__import__(\"base64\").b64encode(b\"pk-lf-9:sk-lf-9\").decode() and r[\"spans\"][0][\"attrs\"].get(\"session.id\") for r in R)'"
kill $OTPID 2>/dev/null; wait $OTPID 2>/dev/null
api /api/send '{"id":1,"text":"while it was down"}' >/dev/null; wait_idle 1 >/dev/null
sleep 1.5
ok "trace export: offline, the turn waits, and why is said" "api /api/trace_export | grep -q \"Couldn't reach the collector\" && api /api/trace_export | python3 -c \"import json,sys; sys.exit(0 if json.load(sys.stdin)['pending']>=1 else 1)\""
python3 tests/fake_otlp.py 8796 "$OTL" > /dev/null 2>&1 & OTPID=$!
sleep 9
ok "trace export: ...and goes when the receiver is back" "TXQ 'sum(1 for r in R for s in r[\"spans\"] if s[\"name\"]==\"invoke_agent claude\" and r[\"path\"]==\"/v1/traces\")==2'"
kill -TERM $SPID; wait $SPID 2>/dev/null
start
ok "trace export: kept after a restart, its key only as where it is (never plain)" "api '/api/trace_export?folder=$T/txp' | grep -q '\"key\":\"env:C3_TEST_LF_KEY\"' && api /api/trace_export | grep -q 'the collector at' && ! grep -q 'sk-lf-9' '$T/data/trace_export.json'"
ok "trace export: a project back on the setting for everything" "api /api/trace_export '{\"folder\":\"$T/txp\",\"inherit\":true}' | grep -q true && api '/api/trace_export?folder=$T/txp' | grep -q '\"own\":false'"
# --- the trace viewer (work/trace_view, roadmap 23b): the recorded turns, served to the owner, and the page's Traces view ---
ok "trace viewer: only the owner sees the turns" "as $TA /api/trace_view | grep -q owner"
api /api/trace_view > "$T/tv.json"; cp "$T/tv.json" /tmp/c3_tv.json
ok "trace viewer: the turns, newest first, the totals, and what the filters can be" "python3 -c \"import json; o=json.load(open('$T/tv.json')); T=o['turns']; f=o['facets']; import sys; sys.exit(0 if len(T)>=4 and o['totals']['turns']==len(T) and all(T[i]['start_ms']>=T[i+1]['start_ms'] for i in range(len(T)-1)) and 'claude' in f['agents'] and 'grok' in f['agents'] and len(f['days'])>=1 and any(p.endswith('/proj') for p in f['projects']) and 'steps' not in T[0] else 1)\""
ok "trace viewer: filtered by agent, and by project (it, or inside it)" "api '/api/trace_view?agent=grok' | python3 -c \"import json,sys; T=json.load(sys.stdin)['turns']; sys.exit(0 if T and all(t['agent']=='grok' for t in T) else 1)\" && api '/api/trace_view?project=$T/txp' | python3 -c \"import json,sys; T=json.load(sys.stdin)['turns']; sys.exit(0 if T and all(t['project'].endswith('/txp') for t in T) else 1)\""
TVID=$(python3 -c "import json; T=[t for t in json.load(open('$T/tv.json'))['turns'] if t['agent']=='claude' and t['nsteps']>0]; print(T[0]['trace_id']+' '+T[0]['day'])")
ok "trace viewer: a turn with its steps and its timeline" "api '/api/trace_view/turn?trace=${TVID% *}&day=${TVID#* }' | python3 -c \"import json,sys; x=json.load(sys.stdin); sys.exit(0 if x['steps'][0]['name']=='Read' and 'turn  ' in x['timeline'] and x['dur_ms']>0 else 1)\" && api '/api/trace_view/turn?trace=00ff' | grep -q 'no such turn'"
cat > "$T/tvpage.py" <<PY
from playwright.sync_api import sync_playwright
with sync_playwright() as p:
    b = p.chromium.launch(); pg = b.new_page(viewport={"width": 420, "height": 860})
    pg.goto("http://127.0.0.1:$PORT/?t=$TOK"); pg.wait_for_selector("#tr:not(.hide)", timeout=8000); pg.click("#tr")
    pg.wait_for_selector(".tv", timeout=8000); n = pg.locator(".tv").count(); tot = pg.inner_text("#tvt")
    pg.locator(".tv").filter(has_text="claude").first.click(); pg.wait_for_selector(".tl .tr", timeout=8000); rows = pg.locator(".tl .tr").count(); first = pg.inner_text(".tl .tr >> nth=0")
    pg.select_option("#fa", "grok"); pg.wait_for_timeout(1500); only = pg.locator(".tv").count(); grok = all("grok" in pg.inner_text(e) for e in [".tv >> nth=%d" % i for i in range(only)])
    pg.screenshot(path="$T/tvpage.png", full_page=True); b.close()
    print("PAGE", n, rows, only, grok, "turns" in tot, first.startswith("turn"))
PY
python3 "$T/tvpage.py" > "$T/tvpage.txt" 2>&1; cp "$T/tvpage.png" /tmp/c3_tvpage.png 2>/dev/null
ok "trace viewer on the remote page: the Traces view, a turn's timeline, filtered by agent" "grep -q 'PAGE' '$T/tvpage.txt' && python3 -c \"import sys; w=open('$T/tvpage.txt').read().split('PAGE')[1].split(); sys.exit(0 if int(w[0])>=4 and int(w[1])>=2 and 1<=int(w[2])<int(w[0]) and w[3]=='True' and w[4]=='True' and w[5]=='True' else 1)\""
# --- a tracing tool on the server's machine (work/trace_local, roadmap 24): a stand-in Phoenix (its health check, OTLP) ---
TLL="$T/tl.jsonl"
python3 tests/fake_otlp.py 8798 "$TLL" --get /healthz > /dev/null 2>&1 & TLPID=$!
sleep 0.8
ok "local tool: only the owner" "as $TA /api/trace_local | grep -q owner"
ok "local tool: what each takes (Langfuse, Jaeger, Phoenix), with the commands" "api /api/trace_local | python3 -c \"import json,sys; t={x['id']:x for x in json.load(sys.stdin)['tools']}; sys.exit(0 if set(t)=={'langfuse','jaeger','phoenix'} and 'docker compose up' in t['langfuse']['guide'] and t['langfuse']['keys'] and '4318:4318' in t['jaeger']['guide'] else 1)\""
ok "local tool: not running, said, with how you'd know it's up" "api /api/trace_local/check '{\"tool\":\"jaeger\",\"url\":\"http://127.0.0.1:8799\"}' | grep -q 'Nothing answers at http://127.0.0.1:8799: is Jaeger started?'"
ok "local tool: running, said" "api /api/trace_local/check '{\"tool\":\"phoenix\",\"url\":\"http://127.0.0.1:8798\"}' | grep -q 'Arize Phoenix is running at http://127.0.0.1:8798'"
ok "local tool: used for traces: the preset set, and it's ready" "api /api/trace_local/use '{\"tool\":\"phoenix\",\"url\":\"http://127.0.0.1:8798\"}' | grep -q 'Traces go to Arize Phoenix on the server.s machine from now on. Arize Phoenix is running' && api /api/trace_export | grep -q 'the collector at http://127.0.0.1:8798/v1/traces'"
ok "local tool: Langfuse needs its keys" "api /api/trace_local/use '{\"tool\":\"langfuse\",\"url\":\"http://127.0.0.1:8798\"}' | grep -q 'public key'"
api /api/send '{"id":1,"text":"to the local tool"}' >/dev/null; wait_idle 1 >/dev/null; sleep 2.5
ok "local tool: a turn's spans arrive there" "grep -q 'invoke_agent claude' '$TLL'"
kill $TLPID 2>/dev/null
api /api/trace_export '{"kind":"off"}' >/dev/null
# --- the plain-language mode (work/plain_lang, roadmap 25b): a project's level, a thread's own, the rules then a reminder, tightening ---
mkdir -p "$T/pl"
PLID=$(api /api/new "{\"folder\":\"$T/pl\"}" | python3 -c "import json,sys; print(json.load(sys.stdin)['id'])")
INL() { python3 -c "import json,sys; L=[l for l in open('$T/in.log') if '\"type\":\"user\"' in l and sys.argv[1] in l]; sys.exit(0 if L and eval(sys.argv[2]) else 1)" "$1" "$2"; }
ok "plain language: off to begin with, the thread as its project" "api '/api/plain?id=$PLID' | grep -q '\"thread\":\"project\",\"project\":\"off\",\"level\":\"off\"'"
ok "plain language: a level that isn't one, refused" "api /api/plain '{\"id\":$PLID,\"level\":\"loud\"}' | grep -q 'off, light, standard or strict'"
ok "plain language: standard for the project, in .c3code/language.json" "api /api/plain '{\"id\":$PLID,\"level\":\"standard\",\"scope\":\"project\"}' | grep -q '\"level\":\"standard\"' && grep -q '\"plain\": \"standard\"' '$T/pl/.c3code/language.json'"
api /api/send "{\"id\":$PLID,\"text\":\"plain first message\"}" >/dev/null; wait_idle $PLID >/dev/null
api /api/send "{\"id\":$PLID,\"text\":\"plain second message\"}" >/dev/null; wait_idle $PLID >/dev/null
ok "plain language: the rules go with the first message, a reminder with the next" "INL 'plain first message' '\"Plain-language mode (standard)\" in L[-1] and \"10. Use simple\" in L[-1]' && INL 'plain second message' '\"(Plain-language mode, standard: keep to its rules\" in L[-1] and \"1. Keep sentences short\" not in L[-1]'"
ok "plain language: the thread shows what you typed" "api '/api/thread?id=$PLID' | python3 -c \"import json,sys; E=[e['text'] for e in json.load(sys.stdin)['requests']]; sys.exit(0 if E[-2:]==['plain first message','plain second message'] else 1)\""
ok "plain language: strict for the thread, over the project; kept" "api /api/plain '{\"id\":$PLID,\"level\":\"strict\"}' | grep -q '\"thread\":\"strict\",\"project\":\"standard\",\"level\":\"strict\"'"
api /api/send "{\"id\":$PLID,\"text\":\"plain third message\"}" >/dev/null; wait_idle $PLID >/dev/null
ok "plain language: the rules again, at the new level" "INL 'plain third message' '\"Plain-language mode (strict)\" in L[-1] and \"14. Give numbers\" in L[-1]'"
api /api/plain/tighten "{\"id\":$PLID,\"text\":\"pls maybe look at the port thing\"}" > "$T/tg.json"
for i in $(seq 1 40); do api "/api/plain/tighten?id=$PLID" | grep -q '"state":"done"' && break; sleep 0.3; done
ok "plain language: a request tightened by a helper (the rewrite request, not the mode's block before it), for you to check" "grep -q working '$T/tg.json' && api '/api/plain/tighten?id=$PLID' | grep -q '\"state\":\"done\",\"text\":\"' && INL 'pls maybe look at the port thing' 'L[-1].find(\"Rewrite the request below\") < L[-1].find(\"Plain-language mode (strict)\") and L[-1].find(\"Rewrite the request below\") >= 0'"
# --- the checker (work/ste_check, roadmap 26b) ---
ok "checker: text checked at a level (the passive, two instructions; a score)" "api /api/plain/check '{\"text\":\"The file was changed. Run it and push it. It works.\",\"level\":\"standard\"}' | python3 -c \"import json,sys; o=json.load(sys.stdin); sys.exit(0 if o['score']==33 and o['marked']==2 and o['counts']['passive']==1 and o['counts']['more than one instruction']==1 and '**was changed**' in o['report'] else 1)\""
ok "checker: the last reply's marks" "api '/api/plain/check?id=$PLID' | python3 -c \"import json,sys; o=json.load(sys.stdin); sys.exit(0 if o['total']>0 and 'sentences keep' in o['report'] and o['level']=='strict' else 1)\""
ok "checker: only the owner sets what it does" "as $TA /api/plain/settings '{\"handback\":true}' | grep -q owner && api /api/plain/settings | grep -q '\"handback\":false'"
ok "checker: a dictionary that isn't there, said" "api /api/plain/settings '{\"dictionary\":\"$T/nope.txt\"}' | grep -q \"couldn't read\""
printf 'the\nport\nset\nin\nsee\nalso\nand\nwhich\ndo\nnot\nexist\nbe\n' > "$T/dict.txt"
ok "checker: your dictionary" "api /api/plain/settings '{\"dictionary\":\"$T/dict.txt\",\"handback\":true}' | grep -q '\"words\":12' && api /api/plain/check '{\"text\":\"The port utilizes it.\",\"level\":\"light\"}' | grep -q 'utilizes'"
api /api/plain/settings '{"dictionary":""}' >/dev/null
NHB0=$(grep -c 'Plain-language check (strict)' "$T/in.log")
api /api/send "{\"id\":$PLID,\"text\":\"plain check me\"}" >/dev/null
for i in $(seq 1 60); do [ "$(grep -c 'Plain-language check (strict)' "$T/in.log")" -ge $((NHB0+2)) ] && wait_idle $PLID >/dev/null && break; sleep 0.5; done
sleep 2; wait_idle $PLID >/dev/null
ok "checker: the worst sentences handed back to the agent, at most twice a request, said in the thread" "[ \$(grep -c 'Plain-language check (strict)' '$T/in.log') -eq $((NHB0+2)) ] && api '/api/thread?id=$PLID' | python3 -c \"import json,sys; o=json.load(sys.stdin); sys.exit(0 if json.dumps(o).count('The checker handed the worst sentences back')==2 else 1)\""
ok "checker: the last reply's score, with the thread's mode" "api '/api/plain?id=$PLID' | grep -q '\"last_reply\":{\"score\":'"
api /api/plain/settings '{"handback":false}' >/dev/null
# --- does plain language help? (work/plain_trial, roadmap 27b) ---
ok "trial: a level is needed, not off" "api /api/plain/trial '{\"id\":$RB,\"text\":\"x\",\"level\":\"off\"}' | grep -q 'light, standard or strict'"
ok "trial: not outside a git repository" "api /api/plain/trial '{\"id\":$PLID,\"text\":\"x\",\"level\":\"standard\"}' | grep -q \"isn't in a git repository\""
TRID=$(api /api/plain/trial "{\"id\":$RB,\"text\":\"make the trial port configurable\",\"level\":\"standard\"}" | python3 -c "import json,sys; print(json.load(sys.stdin)['trial'])")
for i in $(seq 1 80); do api "/api/plain/trial?trial=$TRID" | grep -q '"state":"done"' && break; sleep 0.5; done
api "/api/plain/trial?trial=$TRID" > "$T/trial.json"
ok "trial: two sides on the base's agent, in worktrees, the mode off and on; the task to both, the rules to one" "python3 -c \"import json; o=json.load(open('$T/trial.json')); print(o['off'], o['on'])\" > /dev/null && api /api/threads | python3 -c \"import json,sys; T=[t for t in json.load(sys.stdin) if t['title'].startswith('Plain trial $TRID ')]; sys.exit(0 if len(T)==2 and all(t['agent']=='Claude' and '.worktrees' in t.get('folder','') for t in T) else 1)\" && [ \$(grep 'make the trial port configurable' '$T/in.log' | wc -l) -eq 2 ] && [ \$(grep 'make the trial port configurable' '$T/in.log' | grep -c 'Plain-language mode (standard)') -eq 1 ]"
ok "trial: the report when both have settled, said for what it is; the base thread told" "python3 -c \"import json,sys; o=json.load(open('$T/trial.json')); r=o.get('report',''); sys.exit(0 if o['state']=='done' and '| without the mode | with it (standard) |' in r and 'one run of each' in r else 1)\" && api '/api/thread?id=$RB' | grep -q 'Plain trial $TRID: the report is ready'"
# --- the review gate (work/review_gate, roadmap 28b): the commit waits for another agent's review ---
kill -TERM $SPID; wait $SPID 2>/dev/null
export FAKE_REPLY_FILE=fake_gate.txt; start; unset FAKE_REPLY_FILE   # (the reviewer's verdict, in the project's folder)
mkdir -p "$T/gate" && (cd "$T/gate" && git init -q -b main && git config user.email t@t && git config user.name T && printf 'fake_*\n' > .gitignore && echo v0 > a.txt && printf -- '- No debug prints.\n' > AGENTS.md && git add -A && git commit -qm init)
GT=$(api /api/new "{\"folder\":\"$T/gate\"}" | python3 -c "import json,sys; print(json.load(sys.stdin)['id'])")
gate_said() { for i in $(seq 1 80); do api "/api/thread?id=$GT" | grep -q "$1" && return 0; sleep 0.25; done; return 1; }
gate_commits() { (cd "$T/gate" && git log --format=%s | wc -l | tr -d ' '); }
ok "gate: only the server's owner turns it on" "! as $TA /api/review_gate '{\"id\":$GT,\"on\":true}' | grep -q '\"on\":true' && api '/api/review_gate?id=$GT' | grep -q '\"on\":false'"
ok "gate: on for the project, kept in the data folder" "api /api/review_gate '{\"id\":$GT,\"on\":true}' | grep -q '\"on\":true' && grep -q '$T/gate' '$T/data/review_gate.json'"
printf 'CHANGES\n- a.txt:1: v1 is not a version\n' > "$T/gate/fake_gate.txt"; echo v1 > "$T/gate/a.txt"
ok "gate: the commit waits for the review" "api /api/commit '{\"id\":$GT,\"action\":\"commit\",\"message\":\"Bump\"}' | grep -q '\"review\":true'"
ok "gate: changes asked for: the findings in the thread, and it waits for you (listed as needing you)" "gate_said 'Review gate: waiting for you' && gate_said 'changes requested (1 problem)' && api '/api/thread?id=$GT' | python3 -c \"import json,sys; g=json.load(sys.stdin)['review_gate']; sys.exit(0 if g['state']=='waiting' and g['verdict']=='changes' and 'a.txt:1: v1 is not a version' in g['findings'] and g['choices']==['commit','send','neither'] else 1)\" && api /api/threads | python3 -c \"import json,sys; sys.exit(0 if [t for t in json.load(sys.stdin) if t['id']==$GT][0]['waiting'] else 1)\" && [ \$(gate_commits) = 1 ]"
ok "gate: the reviewer had the rules, the diff and the verdict to give" "grep 'Review these changes before they are committed' '$T/in.log' | grep -q 'No debug prints.' && grep 'Review these changes' '$T/in.log' | grep -q 'Your first line must be exactly APPROVE or CHANGES'"
ok "gate: a second commit while it waits, refused" "api /api/commit '{\"id\":$GT,\"action\":\"commit\"}' | grep -q 'already under way'"
ok "gate: an answer that isn't one, refused" "api /api/review_gate/answer '{\"id\":$GT,\"choice\":\"maybe\"}' | grep -q 'commit, send or neither'"
ok "gate: neither: no commit, nothing sent, said" "api /api/review_gate/answer '{\"id\":$GT,\"choice\":\"neither\"}' | grep -q '\"state\":\"none\"' && gate_said 'the commit didn' && [ \$(gate_commits) = 1 ] && ! grep -q 'A review of your changes found' '$T/in.log'"
ok "gate: nothing waits now: answering, refused" "api /api/review_gate/answer '{\"id\":$GT,\"choice\":\"commit\"}' | grep -q 'Nothing here waits'"
api /api/commit "{\"id\":$GT,\"action\":\"commit\",\"message\":\"Bump\"}" > /dev/null; for i in $(seq 1 80); do api "/api/review_gate?id=$GT" | grep -q '"waiting"' && break; sleep 0.25; done
ok "gate: send: the findings to the agent, no commit" "api /api/review_gate/answer '{\"id\":$GT,\"choice\":\"send\"}' | grep -q '\"state\":\"none\"' && for i in \$(seq 1 40); do grep -q 'A review of your changes found these problems' '$T/in.log' && break; sleep 0.25; done && grep 'A review of your changes found these problems' '$T/in.log' | grep -q 'a.txt:1: v1 is not a version' && [ \$(gate_commits) = 1 ]"
wait_idle $GT >/dev/null; sleep 0.5
api /api/commit "{\"id\":$GT,\"action\":\"commit\",\"message\":\"Bump\"}" > /dev/null; for i in $(seq 1 80); do api "/api/review_gate?id=$GT" | grep -q '"waiting"' && break; sleep 0.25; done
ok "gate: commit anyway: committed, as you chose" "api /api/review_gate/answer '{\"id\":$GT,\"choice\":\"commit\"}' | grep -q '\"state\":\"none\"' && gate_said 'committing anyway' && for i in \$(seq 1 40); do [ \$(gate_commits) = 2 ] && break; sleep 0.25; done && (cd '$T/gate' && git log -1 --format=%s) | grep -q Bump"
printf 'Read it.\n**APPROVE**\n' > "$T/gate/fake_gate.txt"; echo v2 > "$T/gate/a.txt"; sleep 0.5
api /api/commit "{\"id\":$GT,\"action\":\"commit\",\"message\":\"Two\"}" > /dev/null
ok "gate: approved: committed, nothing asked" "gate_said 'Review gate: approved; committing' && for i in \$(seq 1 40); do [ \$(gate_commits) = 3 ] && break; sleep 0.25; done && [ \$(gate_commits) = 3 ] && ! api '/api/thread?id=$GT' | grep -q '\"review_gate\"'"
echo v3 > "$T/gate/a.txt"; wait_idle $GT >/dev/null
ok "gate: the review panel's commit (chosen files' message) is reviewed first too" "api /api/commit '{\"id\":$GT,\"message\":\"Three\"}' | grep -q '\"review\":true' && for i in \$(seq 1 60); do [ \$(gate_commits) = 4 ] && break; sleep 0.25; done && (cd '$T/gate' && git log -1 --format=%s) | grep -q Three"
# findings (roadmap 166): the gate's reply as JSON is kept with the thread, said as a list, shown by its line
printf 'CHANGES\n{"findings":[{"file":"a.txt","line":1,"severity":"trivial","title":"Name it"},{"file":"a.txt","line":1,"severity":"critical","category":"data","title":"Not a version","explanation":"v1 is not one."}]}\n' > "$T/gate/fake_gate.txt"
echo v9 > "$T/gate/a.txt"
api /api/commit "{\"id\":$GT,\"action\":\"commit\",\"message\":\"Nine\"}" >/dev/null
for i in $(seq 1 80); do api "/api/review_gate?id=$GT" | grep -q '"waiting"' && break; sleep 0.25; done
ok "findings: the gate's are kept, the most severe first, open, and said" "api '/api/findings?id=$GT' | python3 -c \"import json,sys; f=json.load(sys.stdin)['findings']; sys.exit(0 if [(x['severity'],x['state'],x['title']) for x in f]==[('critical','open','Not a version'),('trivial','open','Name it')] else 1)\" && gate_said 'Review: 2 findings (1 critical, 1 trivial)' && gate_said 'critical, data\\] a.txt, line 1'"
ok "findings: the diff says which row shows a line" "api '/api/diff?id=$GT&path=a.txt&line=1' | python3 -c \"import json,sys; o=json.load(sys.stdin); sys.exit(0 if o['diff'].split(chr(10))[o['diff'].split(chr(10)).index([l for l in o['diff'].split(chr(10)) if l.startswith('@@')][0])+o['row']]=='+v9' else 1)\""
ok "findings: one dismissed; a state or a place that isn't, refused" "api /api/findings '{\"id\":$GT,\"index\":1,\"state\":\"dismissed\"}' | grep -q '\"dismissed\"' && api /api/findings '{\"id\":$GT,\"index\":0,\"state\":\"sent\"}' | grep -q 'open, resolved or dismissed' && api /api/findings '{\"id\":$GT,\"index\":7,\"state\":\"open\"}' | grep -q 'no such finding'"
api /api/review_gate/answer "{\"id\":$GT,\"choice\":\"send\"}" >/dev/null; sleep 1; wait_idle $GT >/dev/null
ok "findings: sent to the agent: the open ones say so, the dismissed one stays" "api '/api/findings?id=$GT' | python3 -c \"import json,sys; f=json.load(sys.stdin)['findings']; sys.exit(0 if [x['state'] for x in f]==['sent','dismissed'] else 1)\""
ok "gate: off again" "api /api/review_gate '{\"id\":$GT,\"on\":false}' | grep -q '\"on\":false' && ! grep -q '$T/gate' '$T/data/review_gate.json'"
# --- what a restart keeps (roadmap 29): the review gate's question, the other loops, races, plain trials; held, said ---
tid_by() { api /api/threads | python3 -c "import json,sys; m=[t['id'] for t in json.load(sys.stdin) if t['folder']==sys.argv[1]]; print(m[0] if m else 0)" "$1"; }
num() { python3 -c "import json,sys; print(json.load(sys.stdin)[sys.argv[1]])" "$1"; }
api /api/review_gate "{\"id\":$GT,\"on\":true}" >/dev/null
printf 'CHANGES\n- a.txt:1: v4 is not a version\n' > "$T/gate/fake_gate.txt"; echo v4 > "$T/gate/a.txt"; wait_idle $GT >/dev/null
api /api/commit "{\"id\":$GT,\"action\":\"commit\",\"message\":\"Four\"}" >/dev/null; for i in $(seq 1 80); do api "/api/review_gate?id=$GT" | grep -q '"waiting"' && break; sleep 0.25; done
kill -TERM $SPID; wait $SPID 2>/dev/null
export FAKE_REPLY_FILE=fake_gate.txt; SLOW_STEPS=300 SLOW_MS=60 start; unset FAKE_REPLY_FILE   # (slow turns: they're mid-way when it stops)
GT=$(tid_by "$T/gate")
ok "restart: the review gate's question still waits, with its findings, and says so" "api '/api/review_gate?id=$GT' | grep -q '\"waiting\"' && api '/api/review_gate?id=$GT' | grep -q 'v4 is not a version' && gate_said 'still waiting for you after the restart'"
ok "restart: answered after it, the commit as it was asked" "api /api/review_gate/answer '{\"id\":$GT,\"choice\":\"commit\"}' | grep -q '\"state\":\"none\"' && for i in \$(seq 1 40); do (cd '$T/gate' && git log -1 --format=%s) | grep -q Four && break; sleep 0.25; done && (cd '$T/gate' && git log -1 --format=%s) | grep -q Four"
echo v5 > "$T/gate/a.txt"
api /api/commit "{\"id\":$GT,\"action\":\"commit\",\"message\":\"Five\"}" >/dev/null   # (its review is slow: under way when the server stops)
mkdir -p "$T/keep" && (cd "$T/keep" && git init -q -b main && git config user.email t@t && git config user.name T && printf 'fake_*\n*.log\n' > .gitignore && echo k > k.txt && git add -A && git commit -qm init)
KT=$(api /api/new "{\"folder\":\"$T/keep\"}" | num id)
KL=$(api /api/loops "{\"id\":$KT,\"kind\":\"custom\",\"goal\":\"tidy the code\",\"max_iterations\":3}" | num id)
KR=$(api /api/races "{\"id\":$KT,\"task\":\"write the readme\",\"agents\":[\"claude\",\"claude\"]}" | num id)
KP=$(api /api/plain/trial "{\"id\":$KT,\"text\":\"write the notes\",\"level\":\"standard\"}" | num trial)
sleep 2
kill -TERM $SPID; wait $SPID 2>/dev/null
start
GT=$(tid_by "$T/gate"); KT=$(tid_by "$T/keep")
said() { api "/api/thread?id=$1" | grep -q "$2"; }
ok "restart: a review under way is lost, and said so; no commit, nothing waits" "said $GT 'the review was under way when the server stopped' && ! api '/api/thread?id=$GT' | grep -q '\"review_gate\"' && (cd '$T/gate' && git log -1 --format=%s) | grep -q Four"
loopf() { api /api/loops | python3 -c "import json,sys; l=[x for x in json.load(sys.stdin)['loops'] if x['id']==$KL]; print(l[0][sys.argv[1]] if l else '')" "$1"; }
ok "restart: a running loop comes back paused, the same number, on its thread; said" "[ \"\$(loopf state)\" = paused ] && loopf why | grep -q 'server restarted' && [ \"\$(loopf thread)\" = $KT ] && said $KT 'custom loop was running when the server stopped: it.s paused at iteration 1'"
racef() { api /api/races | python3 -c "import json,sys; r=[x for x in json.load(sys.stdin)['races'] if x['id']==$KR]; print(eval(sys.argv[1]) if r else '')" "$1"; }
ok "restart: a race comes back, its attempts cut off as interrupted; said" "[ \"\$(racef \"[a['state'] for a in r[0]['attempts']]\")\" = \"['interrupted', 'interrupted']\" ] && said \$(racef \"r[0]['attempts'][0]['thread']\") 'Race $KR was under way when the server stopped: 2 attempts were cut off'"
ok "restart: a trial not yet reported comes back held; said" "api '/api/plain/trial?trial=$KP' | grep -q '\"state\":\"held\"' && said $KT 'Plain trial $KP was under way when the server stopped'"
ok "restart: /api/held lists what you can go on with: the race (2 of 2 cut off) and the trial" "api /api/held | python3 -c \"import json,sys; h=json.load(sys.stdin); sys.exit(0 if [(r['race'],r['interrupted'],r['attempts']) for r in h['races']]==[($KR,2,2)] and [t['trial'] for t in h['trials']]==[$KP] and h['trials'][0]['task']=='write the notes' else 1)\""
cat > "$T/heldpage.py" <<PY
from playwright.sync_api import sync_playwright
with sync_playwright() as p:
    b = p.chromium.launch(); pg = b.new_page(viewport={"width": 420, "height": 860})
    pg.goto("http://127.0.0.1:$PORT/?t=$TOK"); pg.wait_for_selector("#heldbox", timeout=8000); box = pg.inner_text("#heldbox")
    pg.screenshot(path="$T/heldpage.png", full_page=True)
    pg.click("#heldbox button[data-r='$KR']"); pg.wait_for_timeout(1500); after = pg.inner_text("#heldbox") if pg.locator("#heldbox").count() else ""
    b.close()
    print("PAGE", "Race $KR: write the readme" in box, "(2 of 2 attempts cut off)" in box, "Plain trial $KP: write the notes" in box, "The report now" in box, "Race $KR" not in after, "Plain trial $KP" in after)
PY
python3 "$T/heldpage.py" > "$T/heldpage.txt" 2>&1; cp "$T/heldpage.png" /tmp/c3_heldpage.png 2>/dev/null
ok "restart: the remote page lists them, and the race goes on from it (then only the trial is left)" "grep -q 'PAGE True True True True True True' '$T/heldpage.txt'"
ok "restart: the race went on (its interrupted attempts told to carry on), then nothing's left to resume" "for i in \$(seq 1 20); do grep -q 'The server restarted while you were working' '$T/in.log' && break; sleep 0.25; done && grep -q 'The server restarted while you were working' '$T/in.log' && api /api/races/resume '{\"race\":$KR}' | grep -q 'Nothing in this race was interrupted'"
ok "restart: the trial goes on, then reports when both sides settle" "api /api/plain/trial/resume '{\"trial\":$KP,\"how\":\"go_on\"}' | grep -q '\"state\":\"running\"' && for i in \$(seq 1 60); do api '/api/plain/trial?trial=$KP' | grep -q '\"state\":\"done\"' && break; sleep 0.5; done && api '/api/plain/trial?trial=$KP' | grep -q 'Does plain language help' && api /api/plain/trial/resume '{\"trial\":$KP}' | grep -q 'Its report is made already'"
ok "restart: nothing's held now" "api /api/held | grep -q '\"races\":\[\],\"trials\":\[\]'"
ok "restart: the loop resumes where it was (its next iteration), then stops" "api /api/loops/pause '{\"loop\":$KL}' | grep -q '\"iteration\":2' && api /api/loops/stop '{\"loop\":$KL}' | grep -q '\"stopped\"'"
for x in $(api /api/threads | python3 -c "import json,sys; print(' '.join(str(t['id']) for t in json.load(sys.stdin)))"); do wait_idle $x >/dev/null; done
# --- Claude asks you (roadmap 36b): its can_use_tool requests as approvals here, answered over the API; withdrawn ones go ---
appr() { api "/api/thread?id=$1" | python3 -c "import json,sys; a=json.load(sys.stdin).get('approval'); print(json.dumps(a) if a else '')"; }
wait_appr() { for i in $(seq 1 40); do [ -n "$(appr $1)" ] && return 0; sleep 0.25; done; return 1; }
kill -TERM $SPID; wait $SPID 2>/dev/null
export FAKE_ASK="npm test"; start; unset FAKE_ASK
mkdir -p "$T/ask" && (cd "$T/ask" && git init -q -b main)
AT=$(api /api/new "{\"folder\":\"$T/ask\"}" | num id)
api /api/send "{\"id\":$AT,\"text\":\"run the tests\"}" >/dev/null; wait_appr $AT
ok "Claude's request: an approval here (what, why; always offered: it suggests a rule), listed as needing you" "appr $AT | python3 -c \"import json,sys; a=json.load(sys.stdin); sys.exit(0 if a['text']=='npm test  ·  Command not in allowlist' and a['always'] and a['why']=='rule' else 1)\" && api /api/threads | python3 -c \"import json,sys; sys.exit(0 if [t for t in json.load(sys.stdin) if t['id']==$AT][0]['waiting'] else 1)\""
ok "Always: allowed with Claude Code's own rule, said" "api /api/approve '{\"id\":$AT,\"choice\":1}' | grep -q ok && for i in \$(seq 1 40); do grep -q 'updatedPermissions' '$T/in.log' && break; sleep 0.25; done && grep -q 'perm-1\",\"response\":{\"behavior\":\"allow\",\"updatedInput\":{\"command\":\"npm test\"' '$T/in.log' && said $AT 'own rule for it added' && for i in \$(seq 1 40); do said $AT 'Permission for npm test: allowed with its rule' && break; sleep 0.25; done && said $AT 'Permission for npm test: allowed with its rule'"
wait_idle $AT >/dev/null
api /api/send "{\"id\":$AT,\"text\":\"again\"}" >/dev/null; wait_appr $AT
ok "Deny: denied, said" "api /api/approve '{\"id\":$AT,\"choice\":2}' | grep -q ok && for i in \$(seq 1 40); do said $AT 'Permission for npm test: denied' && break; sleep 0.25; done && said $AT 'Permission for npm test: denied' && grep -q '\"behavior\":\"deny\"' '$T/in.log'"
wait_idle $AT >/dev/null
mkdir -p "$T/auto" && (cd "$T/auto" && git init -q -b main)
UT=$(api /api/new "{\"folder\":\"$T/auto\",\"mode\":\"auto\"}" | num id)
api /api/send "{\"id\":$UT,\"text\":\"go\"}" >/dev/null; wait_appr $UT
ok "auto mode (roadmap 37): a thread in it starts Claude Code with --permission-mode auto" "grep -q -- '--permission-prompt-tool stdio --permission-mode auto' '$T/auto/fake_claude_args.txt'"
api /api/approve "{\"id\":$UT,\"choice\":0}" >/dev/null; wait_idle $UT >/dev/null
kill -TERM $SPID; wait $SPID 2>/dev/null
export FAKE_ASK="rm -rf build" FAKE_ASK_WITHDRAW=1500; start; unset FAKE_ASK FAKE_ASK_WITHDRAW
AT=$(tid_by "$T/ask")
api /api/send "{\"id\":$AT,\"text\":\"clean up\"}" >/dev/null; wait_idle $AT >/dev/null
ok "a request Claude withdraws: gone, said; nothing waits" "said $AT 'Claude no longer needs that approval.' && said $AT 'Permission for rm -rf build: withdrawn' && [ -z \"\$(appr $AT)\" ]"
kill -TERM $SPID; wait $SPID 2>/dev/null
# --- when an MCP server asks you (roadmap 38b): the question here, as needing you; answered over the API and on the page ---
asked() { api "/api/thread?id=$1" | python3 -c "import json,sys; a=json.load(sys.stdin).get('ask'); print(json.dumps(a) if a else '')"; }
wait_ask() { for i in $(seq 1 40); do [ -n "$(asked $1)" ] && return 0; sleep 0.25; done; return 1; }
export FAKE_ELICIT=form; start; unset FAKE_ELICIT
MT=$(api /api/new "{\"folder\":\"$T/ask\"}" | num id)
api /api/send "{\"id\":$MT,\"text\":\"deploy it\"}" >/dev/null; wait_ask $MT
ok "an MCP server's question: here, its form read (in the server's order, labelled), listed as needing you" "asked $MT | python3 -c \"import json,sys; a=json.load(sys.stdin); f=a['fields']; sys.exit(0 if a['server']=='deploy' and a['message']=='Where should it deploy?' and [x['name'] for x in f]==['env','port','notify'] and f[0]['type']=='choice' and f[0]['options'][1]=={'value':'prod','label':'Production'} and f[1]['label']=='Port (a whole number, 1 to 65535; required)' and f[1]['default']=='8080' and a['can_accept'] else 1)\" && api /api/threads | python3 -c \"import json,sys; sys.exit(0 if [t for t in json.load(sys.stdin) if t['id']==$MT][0]['waiting'] else 1)\" && said $MT 'An MCP server asks you (deploy): Where should it deploy?'"
ok "a wrong value refused, said why; nothing sent" "api /api/ask/answer '{\"id\":$MT,\"action\":\"accept\",\"content\":{\"env\":\"prod\",\"port\":70000}}' | grep -q 'Port must be from 1 to 65535.' && [ -n \"\$(asked $MT)\" ]"
ok "accepted: the values as their types (a choice by its label too), sent; nothing waits" "api /api/ask/answer '{\"id\":$MT,\"action\":\"accept\",\"content\":{\"env\":\"Production\",\"port\":\"443\",\"notify\":true}}' | grep -q ok && for i in \$(seq 1 40); do said $MT 'The MCP server got: accept env=prod port=443 notify=true' && break; sleep 0.25; done && said $MT 'The MCP server got: accept env=prod port=443 notify=true' && [ -z \"\$(asked $MT)\" ] && said $MT 'Sent the answer to the MCP server.'"
ok "nothing asks now: answering, refused" "api /api/ask/answer '{\"id\":$MT,\"action\":\"cancel\"}' | grep -q 'Nothing asks here.'"
wait_idle $MT >/dev/null
api /api/send "{\"id\":$MT,\"text\":\"again\"}" >/dev/null; wait_ask $MT
cat > "$T/askpage.py" <<PY
from playwright.sync_api import sync_playwright
with sync_playwright() as p:
    b = p.chromium.launch(); pg = b.new_page(viewport={"width": 420, "height": 860})
    pg.goto("http://127.0.0.1:$PORT/?t=$TOK"); pg.wait_for_selector(".t >> nth=0", timeout=8000)
    pg.evaluate("open_($MT)"); pg.wait_for_selector("#askbox", timeout=8000); box = pg.inner_text("#askbox")
    pg.select_option("#af0", "prod"); pg.fill("#af1", "9000"); pg.check("#af2")
    pg.screenshot(path="$T/askpage.png", full_page=True)
    pg.click("#asksend"); pg.wait_for_timeout(2500); left = pg.locator("#askbox").count()
    b.close()
    print("PAGE", "deploy asks you" in box, "Where should it deploy?" in box, "Port (a whole number, 1 to 65535; required)" in box, left == 0)
PY
python3 "$T/askpage.py" > "$T/askpage.txt" 2>&1; cp "$T/askpage.png" /tmp/c3_askpage.png 2>/dev/null; cp "$T/askpage.txt" /tmp/c3_askpage.txt 2>/dev/null
ok "the remote page: the question and its form; filled in and sent" "grep -q 'PAGE True True True True' '$T/askpage.txt' && for i in \$(seq 1 40); do said $MT 'The MCP server got: accept env=prod port=9000 notify=true' && break; sleep 0.25; done && said $MT 'The MCP server got: accept env=prod port=9000 notify=true'"
wait_idle $MT >/dev/null
api /api/send "{\"id\":$MT,\"text\":\"once more\"}" >/dev/null; wait_ask $MT
ok "declined: said, and the server told" "api /api/ask/answer '{\"id\":$MT,\"action\":\"decline\"}' | grep -q ok && for i in \$(seq 1 40); do said $MT 'The MCP server got: decline' && break; sleep 0.25; done && said $MT 'The MCP server got: decline' && said $MT 'Declined the MCP server'"
wait_idle $MT >/dev/null
kill $OTPID 2>/dev/null
kill -TERM $SPID; wait $SPID 2>/dev/null
# --- Claude's own questions (roadmap 39b): here as Claude's; several choices and your own words, over the API and on the page ---
export FAKE_QUESTION=1; start; unset FAKE_QUESTION
QT=$(api /api/new "{\"folder\":\"$T/ask\"}" | num id)
api /api/send "{\"id\":$QT,\"text\":\"set it up\"}" >/dev/null; wait_ask $QT
ok "Claude's question: here as Claude's, each question a choice that takes your own words (the second, several), listed as needing you" "asked $QT | python3 -c \"import json,sys; a=json.load(sys.stdin); f=a['fields']; sys.exit(0 if a['kind']=='claude' and a['server']=='Claude' and f[0]['type']=='choice' and f[0]['other'] and f[0]['label']=='Database (one of 2 choices, or your own words; required)' and f[0]['description']=='Which database should the app use?' and f[0]['options'][1]=={'value':'SQLite','label':'SQLite \u2014 One file, for one user'} and f[1]['type']=='choices' and f[1]['other'] and len(f[1]['options'])==3 else 1)\" && api /api/threads | python3 -c \"import json,sys; sys.exit(0 if [t for t in json.load(sys.stdin) if t['id']==$QT][0]['waiting'] else 1)\" && said $QT 'Claude asks you: Claude has 2 questions for you. First: Which database should the app use?'"
ok "one left unanswered: refused, said why" "api /api/ask/answer '{\"id\":$QT,\"action\":\"accept\",\"content\":{\"q1\":\"SQLite\"}}' | grep -q 'Checks: choose one or more.' && [ -n \"\$(asked $QT)\" ]"
ok "answered (a choice in your own words; several, with your own words too): Claude gets them as Claude Code takes them" "api /api/ask/answer '{\"id\":$QT,\"action\":\"accept\",\"content\":{\"q1\":\"MariaDB\",\"q2\":[\"Tests\",\"Lint\",\"Spelling\"]}}' | grep -q ok && for i in \$(seq 1 40); do said $QT 'allowed with its questions, answers=.Which database should the app use?.:.MariaDB.,.Which checks should run before each commit?.:.Tests, Lint, Spelling' && break; sleep 0.25; done && said $QT 'allowed with its questions, answers=.Which database should the app use?.:.MariaDB.,.Which checks should run before each commit?.:.Tests, Lint, Spelling' && said $QT 'Sent your answers to Claude.' && [ -z \"\$(asked $QT)\" ]"
wait_idle $QT >/dev/null
api /api/send "{\"id\":$QT,\"text\":\"again\"}" >/dev/null; wait_ask $QT
cat > "$T/qpage.py" <<PY
from playwright.sync_api import sync_playwright
with sync_playwright() as p:
    b = p.chromium.launch(); pg = b.new_page(viewport={"width": 420, "height": 1000})
    pg.goto("http://127.0.0.1:$PORT/?t=$TOK"); pg.wait_for_selector(".t >> nth=0", timeout=8000)
    pg.evaluate("open_($QT)"); pg.wait_for_selector("#askbox", timeout=8000); box = pg.inner_text("#askbox")
    pg.fill("#af0", "SQLite"); pg.check("#af1_0"); pg.check("#af1_2"); pg.fill("#af1_o", "Spelling")
    pg.screenshot(path="$T/qpage.png", full_page=True)
    pg.click("#asksend"); pg.wait_for_timeout(2500); left = pg.locator("#askbox").count()
    b.close()
    print("PAGE", "Claude asks you" in box, "Which database should the app use?" in box, "Types \u2014 The type checker" in box, left == 0)
PY
python3 "$T/qpage.py" > "$T/qpage.txt" 2>&1; cp "$T/qpage.png" /tmp/c3_qpage.png 2>/dev/null; cp "$T/qpage.txt" /tmp/c3_qpage.txt 2>/dev/null
ok "the remote page: Claude's questions, a choice you can type, several to tick and your own words; sent" "grep -q 'PAGE True True True True' '$T/qpage.txt' && for i in \$(seq 1 40); do said $QT 'answers=.Which database should the app use?.:.SQLite.,.Which checks should run before each commit?.:.Tests, Types, Spelling' && break; sleep 0.25; done && said $QT 'answers=.Which database should the app use?.:.SQLite.,.Which checks should run before each commit?.:.Tests, Types, Spelling'"
wait_idle $QT >/dev/null
api /api/send "{\"id\":$QT,\"text\":\"once more\"}" >/dev/null; wait_ask $QT
ok "declined: Claude told, in words it reads" "api /api/ask/answer '{\"id\":$QT,\"action\":\"decline\"}' | grep -q ok && for i in \$(seq 1 40); do said $QT 'chose not to answer these questions' && break; sleep 0.25; done && said $QT 'denied answers=none message=The user chose not to answer these questions' && said $QT 'Declined Claude.s questions.'"
wait_idle $QT >/dev/null
kill -TERM $SPID; wait $SPID 2>/dev/null
# --- Claude's plan (roadmap 40b): in the thread in full; approve, approve then its mode, keep planning with your words; the mode follows ---
plan_of() { api "/api/thread?id=$1" | python3 -c "import json,sys; a=json.load(sys.stdin).get('approval'); print(json.dumps(a) if a and a.get('plan') else '')"; }
wait_plan() { for i in $(seq 1 40); do [ -n "$(plan_of $1)" ] && return 0; sleep 0.25; done; return 1; }
export FAKE_PLAN=1; start; unset FAKE_PLAN
PT=$(api /api/new "{\"folder\":\"$T/ask\",\"mode\":\"plan\"}" | num id)
api /api/send "{\"id\":$PT,\"text\":\"plan the notes table\"}" >/dev/null; wait_plan $PT
ok "Claude's plan: an approval that is the plan, with the mode it suggests; in the thread in full" "plan_of $PT | python3 -c \"import json,sys; a=json.load(sys.stdin); sys.exit(0 if a['plan'] and a['always'] and a['plan_mode']=='acceptEdits' and '3. Run the tests.' in a['text'] else 1)\" && said $PT \"Claude.s plan, for you to approve\" && said $PT '3. Run the tests.'"
ok "approved, then its mode: Claude Code told; the thread's mode follows" "api /api/approve '{\"id\":$PT,\"choice\":1}' | grep -q ok && for i in \$(seq 1 40); do said $PT 'The plan: approved, then acceptEdits with the plan.' && break; sleep 0.25; done && said $PT 'Plan approved; Claude Code will work in acceptEdits mode from here.' && said $PT 'Claude Code is now in acceptEdits mode.' && api /api/threads | python3 -c \"import json,sys; sys.exit(0 if [t for t in json.load(sys.stdin) if t['id']==$PT][0].get('mode')=='acceptEdits' else 1)\""
wait_idle $PT >/dev/null
api /api/send "{\"id\":$PT,\"text\":\"and the tags table\"}" >/dev/null; wait_plan $PT
ok "keep planning: your words go with it" "api /api/approve '{\"id\":$PT,\"choice\":2,\"message\":\"Use one table for both\"}' | grep -q ok && for i in \$(seq 1 40); do said $PT 'The plan: sent back: Use one table for both.' && break; sleep 0.25; done && said $PT 'The plan: sent back: Use one table for both.' && said $PT 'Sent the plan back to keep planning: Use one table for both'"
wait_idle $PT >/dev/null
api /api/send "{\"id\":$PT,\"text\":\"once more\"}" >/dev/null; wait_plan $PT
cat > "$T/plpage.py" <<PY
from playwright.sync_api import sync_playwright
with sync_playwright() as p:
    b = p.chromium.launch(); pg = b.new_page(viewport={"width": 420, "height": 1000})
    pg.goto("http://127.0.0.1:$PORT/?t=$TOK"); pg.wait_for_selector(".t >> nth=0", timeout=8000)
    pg.evaluate("open_($PT)"); pg.wait_for_selector("#planbox", timeout=8000); box = pg.inner_text("#planbox")
    pg.fill("#planwhy", "Add an index too"); pg.wait_for_timeout(2500); kept = pg.input_value("#planwhy")
    pg.screenshot(path="$T/plpage.png", full_page=True)
    pg.click("#planbox button[data-c=\"2\"]"); pg.wait_for_timeout(2500); left = pg.locator("#planbox").count()
    b.close()
    print("PAGE", "Claude\u2019s plan, for you to approve" in box, "Run the tests." in box, "Approve, then accept edits" in box, kept == "Add an index too", left == 0)
PY
python3 "$T/plpage.py" > "$T/plpage.txt" 2>&1; cp "$T/plpage.png" /tmp/c3_plpage.png 2>/dev/null; cp "$T/plpage.txt" /tmp/c3_plpage.txt 2>/dev/null
ok "the remote page: the plan, its answers; what you'd change kept as it refreshes, and sent with Keep planning" "grep -q 'PAGE True True True True True' '$T/plpage.txt' && for i in \$(seq 1 40); do said $PT 'sent back: Add an index too' && break; sleep 0.25; done && said $PT 'sent back: Add an index too'"
wait_idle $PT >/dev/null
kill -TERM $SPID; wait $SPID 2>/dev/null
# --- limits and retries (roadmap 42b): a retry in the thread's state while it lasts; a limit's warning said once; one reached said, in /api/me and /api/agent_health ---
export FAKE_RETRY=4000 FAKE_LIMIT=warning; start; unset FAKE_RETRY FAKE_LIMIT
LT=$(api /api/new "{\"folder\":\"$T/ask\"}" | num id)
api /api/send "{\"id\":$LT,\"text\":\"go\"}" >/dev/null
for i in $(seq 1 30); do api "/api/thread?id=$LT" | grep -q '"retrying"' && break; sleep 0.2; done
ok "a retry: in the thread's state while it lasts, with why; and in the list" "api '/api/thread?id=$LT' | grep -q '\"retrying\":\"Retrying, 2 of 10, in 8s: the API is overloaded (529).\"' && api /api/threads | grep -q '\"retrying\"'"
cat > "$T/lmpage.py" <<PY
from playwright.sync_api import sync_playwright
with sync_playwright() as p:
    b = p.chromium.launch(); pg = b.new_page(viewport={"width": 420, "height": 900})
    pg.goto("http://127.0.0.1:$PORT/?t=$TOK"); pg.wait_for_selector(".t >> nth=0", timeout=8000)
    pg.evaluate("open_($LT)"); pg.wait_for_function("document.getElementById('retry').textContent.length > 0", timeout=4000)
    print("PAGE", pg.inner_text("#retry"))
    b.close()
PY
python3 "$T/lmpage.py" > "$T/lmpage.txt" 2>&1
ok "the remote page: the retry, while it lasts" "grep -q 'PAGE Retrying, 2 of 10' '$T/lmpage.txt'"
wait_idle $LT >/dev/null
ok "the retry over: gone from the thread's state" "! api '/api/thread?id=$LT' | grep -q '\"retrying\"'"
api /api/send "{\"id\":$LT,\"text\":\"again\"}" >/dev/null; wait_idle $LT >/dev/null
ok "a limit's warning: said in the thread, once" "[ \$(api '/api/thread?id=$LT' | grep -o 'Claude has used 86% of its 5-hour limit. It resets at' | wc -l) = 1 ] && api /api/agent_health | grep -q '\"state\":\"warning\"'"
kill -TERM $SPID; wait $SPID 2>/dev/null
export FAKE_LIMIT=reached; start; unset FAKE_LIMIT
api /api/send "{\"id\":$LT,\"text\":\"more\"}" >/dev/null; wait_idle $LT >/dev/null
ok "a limit reached: said in the thread, with when it resets; in /api/me and /api/agent_health" "said $LT 'weekly limit is reached, so it can.t go on until then. It resets at' && api /api/me | grep -q '\"limit\":\"Claude.s weekly limit is reached' && api /api/agent_health | grep -q '\"state\":\"reached\"'"
cat > "$T/lmpage2.py" <<PY
from playwright.sync_api import sync_playwright
with sync_playwright() as p:
    b = p.chromium.launch(); pg = b.new_page(viewport={"width": 420, "height": 900})
    pg.goto("http://127.0.0.1:$PORT/?t=$TOK"); pg.wait_for_selector("#limit", timeout=8000)
    print("PAGE", pg.inner_text("#limit"))
    pg.screenshot(path="$T/lmpage.png")
    b.close()
PY
python3 "$T/lmpage2.py" > "$T/lmpage2.txt" 2>&1; cp "$T/lmpage.png" /tmp/c3_lmpage.png 2>/dev/null
ok "the remote page: a limit reached, with the threads" "grep -q \"PAGE Claude's weekly limit is reached\" '$T/lmpage2.txt'"
kill -TERM $SPID; wait $SPID 2>/dev/null
# --- what was refused or switched (roadmap 43b): in the thread as on the desktop; a session that can't be resumed needs you ---
export FAKE_REFUSED=lost; start; unset FAKE_REFUSED
RT=$(api /api/new "{\"folder\":\"$T/ask\",\"mode\":\"auto\"}" | num id)
api /api/send "{\"id\":$RT,\"text\":\"tidy the shared folder\"}" >/dev/null; wait_idle $RT >/dev/null
ok "a step auto mode refused: in the thread, with why" "said $RT \"Auto mode didn.t allow Bash: It deletes a folder outside the project.\""
ok "a change of model, and Claude Code's warning" "said $RT 'Claude switched from claude-opus-5-5 to claude-sonnet-5-5 after the model declined a request.' && said $RT 'Claude warns: Effort lowered to high'"
ok "a session that can't be saved: said; the thread and the list say it can't be resumed" "said $RT 'so it can.t be resumed later' && api '/api/thread?id=$RT' | grep -q '\"lost\":true' && api /api/threads | grep -q '\"lost\":true'"
cat > "$T/rfpage.py" <<PY
from playwright.sync_api import sync_playwright
with sync_playwright() as p:
    b = p.chromium.launch(); pg = b.new_page(viewport={"width": 420, "height": 900})
    pg.goto("http://127.0.0.1:$PORT/?t=$TOK"); pg.wait_for_selector(".t.need", timeout=8000)
    print("PAGE", pg.inner_text("#list"))
    b.close()
PY
python3 "$T/rfpage.py" > "$T/rfpage.txt" 2>&1; cp "$T/rfpage.txt" /tmp/c3_rfpage.txt 2>/dev/null
ok "the remote page: the thread needs you, as it can't be resumed" "grep -q 'needs you: it can.*t be resumed' '$T/rfpage.txt'"
kill -TERM $SPID; wait $SPID 2>/dev/null
# --- work that outlives the turn (roadmap 44b): the thread's background tasks while they run; each end said; a failed one needs you ---
export FAKE_BG=5000; start; unset FAKE_BG
BT=$(api /api/new "{\"folder\":\"$T/ask\"}" | num id)
api /api/send "{\"id\":$BT,\"text\":\"run the tests in the background\"}" >/dev/null; wait_idle $BT >/dev/null
ok "while it runs: the thread's tasks (not Claude Code's own housekeeping), and the list's count" "api '/api/thread?id=$BT' | grep -q '\"tasks\":\[{\"id\":\"bg1\",\"description\":\"Run the full test suite\",\"kind\":\"local_bash\"' && ! api '/api/thread?id=$BT' | grep -q housekeeping && api /api/threads | grep -q '\"background\":1'"
cat > "$T/bgpage.py" <<PY
from playwright.sync_api import sync_playwright
with sync_playwright() as p:
    b = p.chromium.launch(); pg = b.new_page(viewport={"width": 420, "height": 900})
    pg.goto("http://127.0.0.1:$PORT/?t=$TOK"); pg.wait_for_selector(".t >> nth=0", timeout=8000)
    lst = pg.inner_text("#list")
    pg.evaluate("open_($BT)"); pg.wait_for_function("document.getElementById('bg').textContent.length > 0", timeout=4000)
    print("PAGE", "1 in the background" in lst, pg.inner_text("#bg"))
    b.close()
PY
python3 "$T/bgpage.py" > "$T/bgpage.txt" 2>&1
ok "the remote page: the task under the thread, and the count in the list" "grep -q 'PAGE True .*Run the full test suite .* local_bash .* in the background' '$T/bgpage.txt'"
for i in $(seq 1 40); do said $BT 'A background task finished' && break; sleep 0.25; done
ok "its end, after the turn: said in the thread, with the summary and the output file; gone from the tasks" "said $BT 'A background task finished: Run the full test suite. 212 tests passed. Its output: /tmp/claude/tasks/bg1.output' && api '/api/thread?id=$BT' | grep -q '\"tasks\":\[\]'"
kill -TERM $SPID; wait $SPID 2>/dev/null
export FAKE_BG=1500 FAKE_BG_FAIL=1; start; unset FAKE_BG FAKE_BG_FAIL
api /api/send "{\"id\":$BT,\"text\":\"again\"}" >/dev/null; wait_idle $BT >/dev/null
for i in $(seq 1 40); do said $BT 'A background task failed' && break; sleep 0.25; done
ok "one that failed: said, and the thread needs you until your next message" "said $BT 'A background task failed: Run the full test suite. Exited with code 1' && api /api/threads | grep -q '\"task_failed\":true' && api /api/send '{\"id\":$BT,\"text\":\"seen\"}' | grep -q ok && ! api /api/threads | grep -q '\"task_failed\":true'"
wait_idle $BT >/dev/null
kill -TERM $SPID; wait $SPID 2>/dev/null
# --- MCP servers that didn't start (roadmap 45b): each said once, with what fixes it; the thread needs you ---
export FAKE_MCP=1; start; unset FAKE_MCP
MT=$(api /api/new "{\"folder\":\"$T/ask\"}" | num id)
api /api/send "{\"id\":$MT,\"text\":\"look at the issues\"}" >/dev/null; wait_idle $MT >/dev/null
api /api/send "{\"id\":$MT,\"text\":\"and again\"}" >/dev/null; wait_idle $MT >/dev/null
ok "an MCP server that needs signing in, and one that didn't start: each said once, with what fixes it" "said $MT 'run claude mcp login github' && said $MT 'The MCP server db didn.t start, so Claude can.t use its tools: spawn psql-mcp ENOENT.' && [ \$(api '/api/thread?id=$MT' | grep -o 'The MCP server' | wc -l) -le 4 ] && ! api '/api/thread?id=$MT' | grep -q 'MCP server docs'"
ok "the thread needs you: mcp_trouble in the thread and the list" "api '/api/thread?id=$MT' | grep -q '\"mcp_trouble\":true' && api /api/threads | grep -q '\"mcp_trouble\":true'"
cat > "$T/mcpage.py" <<PY
from playwright.sync_api import sync_playwright
with sync_playwright() as p:
    b = p.chromium.launch(); pg = b.new_page(viewport={"width": 420, "height": 900})
    pg.goto("http://127.0.0.1:$PORT/?t=$TOK"); pg.wait_for_selector(".t.need", timeout=8000)
    print("PAGE", pg.inner_text("#list"))
    b.close()
PY
python3 "$T/mcpage.py" > "$T/mcpage.txt" 2>&1; cp "$T/mcpage.txt" /tmp/c3_mcpage.txt 2>/dev/null
ok "the remote page: the thread needs you, as an MCP server didn't start" "grep -q 'needs you: an MCP server didn.*t start' '$T/mcpage.txt'"
kill -TERM $SPID; wait $SPID 2>/dev/null
# --- Codex's plan (roadmap 46b): the checklist as the turn ends, once; why it changed ---
export FAKE_CODEX_PLAN=1; start; unset FAKE_CODEX_PLAN
CP=$(api /api/new "{\"folder\":\"$T/cproj\",\"agent\":\"codex\"}" | num id)
api /api/send "{\"id\":$CP,\"text\":\"fix the port test\"}" >/dev/null
for k in 1 2; do for i in $(seq 1 40); do api "/api/thread?id=$CP" | grep -q '"approval"' && break; sleep 0.25; done; api /api/approve "{\"id\":$CP,\"choice\":0}" >/dev/null; sleep 0.5; done   # (its first command and edit ask)
wait_idle $CP >/dev/null
ok "Codex's plan: the checklist (done, now, to do), once; why it changed" "api '/api/thread?id=$CP' | python3 -c \"import json,sys; m=json.load(sys.stdin)['markdown']; sys.exit(0 if '- [x] Read the failing test' in m and '- [ ] Fix the port parsing *(now)*' in m and '- [ ] Run the tests' in m and m.count('**Plan**') == 1 and 'Why Codex changed its plan: The test reads PORT as a string' in m else 1)\""
kill -TERM $SPID; wait $SPID 2>/dev/null
# --- the agents' own commands and skills (roadmap 48b): in the API; a local command's answer in the thread; a skill sent as one; the page offers them ---
export FAKE_COMMANDS=1 FAKE_CODEX_SKILLS=1; start; unset FAKE_COMMANDS FAKE_CODEX_SKILLS
CM=$(api /api/new "{\"folder\":\"$T/ask\"}" | num id)
api /api/send "{\"id\":$CM,\"text\":\"hi\"}" >/dev/null; wait_idle $CM >/dev/null
ok "Claude Code's commands: each with what it does, its argument, and what goes in the box" "api '/api/commands?id=$CM' | python3 -c \"import json,sys; o=json.load(sys.stdin); c={x['name']: x for x in o['commands']}; sys.exit(0 if not o['skills'] and c['review-pr']['hint'] == '<number>' and 'team' in c['review-pr']['description'] and c['usage']['insert'] == '/' else 1)\""
api /api/send "{\"id\":$CM,\"text\":\"/usage\"}" >/dev/null; wait_idle $CM >/dev/null
ok "a command it answers itself: its answer in the thread, its lines kept" "api '/api/thread?id=$CM' | python3 -c \"import json,sys; m=json.load(sys.stdin)['markdown']; sys.exit(0 if '**What the command said:**' in m and 'Plan usage  \n5-hour limit: 42% used  \nWeekly limit: 10% used' in m else 1)\""
cat > "$T/cmpage.py" <<PY
from playwright.sync_api import sync_playwright
with sync_playwright() as p:
    b = p.chromium.launch(); pg = b.new_page(viewport={"width": 420, "height": 900})
    pg.goto("http://127.0.0.1:$PORT/?t=$TOK"); pg.wait_for_selector(".t >> nth=0", timeout=8000)
    pg.evaluate("open_($CM)"); pg.wait_for_selector("#box", state="visible", timeout=4000)
    pg.fill("#box", ""); pg.type("#box", "/re")
    pg.wait_for_selector("#cmds button", timeout=4000)
    print("PAGE", pg.inner_text("#cmds").replace("\n", " | "))
    pg.screenshot(path="$T/cmpage.png")
    pg.click("#cmds button:has-text('/review-pr')")
    print("BOX", repr(pg.input_value("#box")))
    b.close()
PY
python3 "$T/cmpage.py" > "$T/cmpage.txt" 2>&1; cp "$T/cmpage.txt" /tmp/c3_cmpage.txt 2>/dev/null; cp "$T/cmpage.png" /tmp/c3_cmpage.png 2>/dev/null
ok "the remote page: as you type \"/\", the agent's commands, with what each does; one picked goes in the box" "grep -q 'PAGE .*/review-pr <number> *| *Review a pull request' '$T/cmpage.txt' && grep -q \"BOX '/review-pr '\" '$T/cmpage.txt'"
CK=$(api /api/new "{\"folder\":\"$T/cproj\",\"agent\":\"codex\"}" | num id)
api /api/send "{\"id\":$CK,\"text\":\"hi\"}" >/dev/null
for k in 1 2; do for i in $(seq 1 40); do api "/api/thread?id=$CK" | grep -q '"approval"' && break; sleep 0.25; done; api /api/approve "{\"id\":$CK,\"choice\":0}" >/dev/null; sleep 0.5; done   # (its first command and edit ask)
wait_idle $CK >/dev/null
rm -f "$T/cproj/fake_codex_skills.txt"
api /api/send "{\"id\":$CK,\"text\":\"\$pdf-reader summarise spec.pdf\"}" >/dev/null; wait_idle $CK >/dev/null
ok "Codex's skills (the ones that are on), with \$; one named in a message goes to Codex as the skill" "api '/api/commands?id=$CK' | python3 -c \"import json,sys; o=json.load(sys.stdin); n=[x['name'] for x in o['commands'] if not x.get('saved')]; sys.exit(0 if o['skills'] and n == ['pdf-reader'] and [x for x in o['commands'] if not x.get('saved')][0]['insert'] == '\$' else 1)\" && grep -q '\"name\":\"pdf-reader\"' '$T/cproj/fake_codex_skills.txt'"
kill -TERM $SPID; wait $SPID 2>/dev/null
# --- a conversation that starts again; what Claude recalled; a link that's done (roadmap 49b, 50b) ---
mkdir -p "$T/rs"; rm -f "$T/rs/fake_claude_args.txt"
export FAKE_MEMORY=1; start; unset FAKE_MEMORY
RS=$(api /api/new "{\"folder\":\"$T/rs\"}" | num id)
api /api/send "{\"id\":$RS,\"text\":\"hi\"}" >/dev/null; wait_idle $RS >/dev/null
ok "the memories Claude recalled: which, and whose" "said $RS 'Claude recalled 2 memories: style.md (yours), review-rules.md (your team.s).'"
api /api/send "{\"id\":$RS,\"text\":\"/clear\"}" >/dev/null; wait_idle $RS >/dev/null
ok "a conversation that starts again: said, with why" "said $RS 'Claude.s context was cleared (/clear): it starts again from here, without what came before.'"
kill -TERM $SPID; wait $SPID 2>/dev/null
export FAKE_ELICIT=url FAKE_ELICIT_COMPLETE=1500; start; unset FAKE_ELICIT FAKE_ELICIT_COMPLETE
api /api/send "{\"id\":$RS,\"text\":\"open the issues\"}" >/dev/null
for i in $(seq 1 40); do api "/api/thread?id=$RS" | grep -q '"ask"' && break; sleep 0.25; done
ASKED=$(api "/api/thread?id=$RS" | grep -c '"ask"')
wait_idle $RS >/dev/null
ok "and the next start resumes the new conversation" "grep -q -- '--resume sess-after-clear' '$T/rs/fake_claude_args.txt'"
ok "a link the server says is done: said; the question answered for you, and gone" "[ $ASKED -ge 1 ] && said $RS 'The MCP server github says what its link asked for is done.' && said $RS 'The MCP server got: accept' && ! api '/api/thread?id=$RS' | grep -q '\"ask\"'"
kill -TERM $SPID; wait $SPID 2>/dev/null
# --- hooks that failed or blocked (roadmap 47b): Claude Code with its hook events; a blocking hook said as an error, a success not ---
export FAKE_HOOK=1; start; unset FAKE_HOOK
mkdir -p "$T/hk"
HK=$(api /api/new "{\"folder\":\"$T/hk\"}" | num id)
api /api/send "{\"id\":$HK,\"text\":\"commit it\"}" >/dev/null; wait_idle $HK >/dev/null
ok "a hook that blocked a step: said as an error, with which, on what, and its output; a success not; hook events asked for" "api '/api/thread?id=$HK' | grep -q '\*\*Error:\*\* A PreToolUse hook (check-secrets) blocked a step: Refusing: .env would be committed.' && ! api '/api/thread?id=$HK' | grep -q 'hook (format)' && grep -q -- '--include-hook-events' '$T/hk/fake_claude_args.txt'"
kill -TERM $SPID; wait $SPID 2>/dev/null
start
ok "plain language: the thread's level kept after a restart" "api '/api/plain?id=$PLID' | grep -q '\"thread\":\"strict\"'"
kill -TERM $SPID; wait $SPID 2>/dev/null
# --- when an agent fails, say why (roadmap 32): its exit code and error in the thread, what fixes it; the sign-in ---
EXP=$(python3 -c "import datetime; print((datetime.datetime.now(datetime.timezone.utc)+datetime.timedelta(days=5)).strftime('%Y-%m-%dT%H:%M:%S.000Z'))")
export FAKE_AUTH_JSON="{\"loggedIn\": true, \"authMethod\": \"claude.ai\", \"loginExpiresAt\": \"$EXP\"}" FAKE_DIE_MID_TURN="write failed: ENOSPC: no space left on device, write"; start; unset FAKE_DIE_MID_TURN
ok "sign-in: ends within a week: said by /api/agent_health and /api/me, and on the server's output" "for i in \$(seq 1 40); do api /api/agent_health | grep -q '\"soon\"' && break; sleep 0.25; done && api /api/agent_health | grep -q 'claude auth login' && api /api/me | grep -q '\"notice\":\"Sign in to Claude Code again soon: claude auth login' && api /api/me | grep -q 'Its sign-in ends between' && grep -q 'c3code-server: Sign in to Claude Code again soon' '$T/out.txt'"
cat > "$T/notepage.py" <<PY
from playwright.sync_api import sync_playwright
with sync_playwright() as p:
    b = p.chromium.launch(); pg = b.new_page(viewport={"width": 420, "height": 860})
    pg.goto("http://127.0.0.1:$PORT/?t=$TOK"); pg.wait_for_selector("#notice", timeout=8000); print("NOTE", pg.inner_text("#notice")); b.close()
PY
python3 "$T/notepage.py" > "$T/notepage.txt" 2>&1
ok "sign-in: the remote page says it too (roadmap 33)" "grep -q 'NOTE Sign in to Claude Code again soon: claude auth login' '$T/notepage.txt'"
FT=$(api /api/new "{\"folder\":\"$T/keep\"}" | num id)
api /api/send "{\"id\":$FT,\"text\":\"tidy up\"}" >/dev/null; wait_idle $FT >/dev/null
ok "an agent that stops mid-turn: its exit code and its error in the thread, and what fixes it" "said $FT 'Claude stopped (exit code 1): write failed: ENOSPC: no space left on device' && said $FT 'The disk is full'"
ok "and in the turn's trace" "sleep 0.5; cat '$T'/data/traces/*.jsonl | grep -q 'Claude stopped (exit code 1): write failed: ENOSPC'"
kill -TERM $SPID; wait $SPID 2>/dev/null
export FAKE_AUTH_JSON='{"loggedIn": false, "authMethod": "none"}' FAKE_FAIL_START="Error: Invalid API key · Please run /login"; start; unset FAKE_FAIL_START FAKE_AUTH_JSON
api /api/send "{\"id\":$FT,\"text\":\"again\"}" >/dev/null; wait_idle $FT >/dev/null
ok "an agent that fails to start: said so, with its error, not its stack, and the sign-in to fix it" "said $FT 'Claude failed to start (exit code 1): Invalid API key' && ! api '/api/thread?id=$FT' | grep -q 'cli.js:1:1' && said $FT 'Sign in again: claude auth login'"
ok "sign-in: signed out, said" "for i in \$(seq 1 40); do api /api/agent_health | grep -q '\"signed_out\"' && break; sleep 0.25; done && api /api/me | grep -q 'isn.t signed in'"
kill -TERM $SPID; wait $SPID 2>/dev/null
# --- an agent that can't be run (roadmap 165): Claude Code 2.1.346 exits 126 when npm 12 skipped its install script ---
export FAKE_FAIL_START="npm skipped the install script of Claude Code. Run: npm rebuild -g @anthropic-ai/claude-code" FAKE_FAIL_CODE=126; start; unset FAKE_FAIL_START FAKE_FAIL_CODE
api /api/send "{\"id\":$FT,\"text\":\"once more\"}" >/dev/null; wait_idle $FT >/dev/null
ok "an agent that can't be run: its exit code 126 and its words, and what fixes it" "said $FT 'Claude failed to start (exit code 126): npm skipped the install script' && said $FT 'installed but couldn.t run' && said $FT 'Do what its message says'"
kill -TERM $SPID; wait $SPID 2>/dev/null
# --- an agent that is signed out (roadmap 51): a turn that fails because of it says so, with how to sign in ---
mkdir -p "$T/so"
export FAKE_SIGNED_OUT=1 FAKE_CODEX_SIGNED_OUT=1; start; unset FAKE_SIGNED_OUT FAKE_CODEX_SIGNED_OUT
SO=$(api /api/new "{\"folder\":\"$T/so\"}" | num id)
api /api/send "{\"id\":$SO,\"text\":\"what is the project about?\"}" >/dev/null; wait_idle $SO >/dev/null
ok "Claude Code signed out: said, with how to sign in" "said $SO 'Claude Code is signed out (its sign-in ended and couldn.t be renewed), so it didn.t answer. Sign in again: claude auth login'"
SX=$(api /api/new "{\"folder\":\"$T/so\",\"agent\":\"codex\"}" | num id)
api /api/send "{\"id\":$SX,\"text\":\"read it\"}" >/dev/null; wait_idle $SX >/dev/null
ok "Codex signed out: its error, and said, with how to sign in" "said $SX 'Turn failed: unexpected status 401' && said $SX 'Codex is signed out (its sign-in ended and couldn.t be renewed). Sign in again: codex logout, then codex login'"
kill -TERM $SPID; wait $SPID 2>/dev/null
# --- which account, and why Claude Code failed (roadmap 53b): the account said as a session starts; when its sign-in ends, from its turns; an error code with its fix ---
mkdir -p "$T/acct"
EXP=$(python3 -c "import datetime; print((datetime.datetime.now(datetime.timezone.utc)+datetime.timedelta(days=5)).strftime('%Y-%m-%dT%H:%M:%S.000Z'))")
export FAKE_AUTH_JSON='{"loggedIn": true, "authMethod": "claude.ai"}' FAKE_ACCOUNT='{"email":"me@example.com","subscriptionType":"max","organization":"Acme"}' FAKE_CRED_EXPIRES="$EXP" FAKE_CODEX_ACCOUNT=1; start; unset FAKE_ACCOUNT FAKE_CRED_EXPIRES FAKE_CODEX_ACCOUNT
AC=$(api /api/new "{\"folder\":\"$T/acct\"}" | num id)
api /api/send "{\"id\":$AC,\"text\":\"tidy up\"}" >/dev/null; wait_idle $AC >/dev/null
ok "Claude Code's account: said as its session starts" "said $AC 'Claude Code is signed in as me@example.com (Claude Max, Acme)'"
ok "when its sign-in ends, from its turns (auth status gave no date): said by /api/agent_health and /api/me" "for i in \$(seq 1 40); do api /api/agent_health | grep -q '\"soon\"' && break; sleep 0.25; done && api /api/me | grep -q '\"notice\":\"Sign in to Claude Code again soon'"
AX=$(api /api/new "{\"folder\":\"$T/acct\",\"agent\":\"codex\"}" | num id)
api /api/send "{\"id\":$AX,\"text\":\"read it\"}" >/dev/null; wait_idle $AX >/dev/null
ok "Codex's account: said as its session starts" "said $AX 'Codex is signed in as me@example.com (ChatGPT Plus)'"
kill -TERM $SPID; wait $SPID 2>/dev/null
export FAKE_AGENT_ERROR=billing_error; start; unset FAKE_AGENT_ERROR FAKE_AUTH_JSON
api /api/send "{\"id\":$AC,\"text\":\"again\"}" >/dev/null; wait_idle $AC >/dev/null
ok "an error code: said with its fix, once; Claude Code's own words for it not a reply" "said $AC 'Claude Code couldn.t bill its account (a payment, a plan or its credit), so it didn.t answer. Check the account.s billing' && [ \$(api '/api/thread?id=$AC' | grep -o 'bill its account' | wc -l) = 1 ] && [ \$(api '/api/thread?id=$AC' | grep -o 'credit balance is too low' | wc -l) = 1 ]"
kill -TERM $SPID; wait $SPID 2>/dev/null
# --- signing an agent in (roadmap 52b): the agents run here, where no browser opens: Claude Code's manual link, and its code pasted back; Codex's device code ---
export FAKE_SIGNIN_CODE=GOODCODE FAKE_SIGNIN_MS=1500; start
api /api/signin '{"agent":"claude"}' >/dev/null
for i in $(seq 1 40); do api /api/signin | grep -q '"needs_code":true' && break; sleep 0.25; done
ok "Claude Code: its manual link, waiting for the code its page shows" "api /api/signin | python3 -c \"import json,sys; o=json.load(sys.stdin); sys.exit(0 if o['state']=='waiting' and o['agent']=='claude' and 'fake=manual' in o['url'] and o['needs_code'] else 1)\""
api /api/signin/code '{"code":" GOODCODE#ST1 "}' >/dev/null
for i in $(seq 1 40); do api /api/signin | grep -q '"state":"done"' && break; sleep 0.25; done
ok "its code pasted back: signed in, said with the account" "api /api/signin | grep -q 'Claude Code is signed in as me@example.com (Claude Max).' && grep -q 'c3code-server: Claude Code is signed in as me@example.com' '$T/out.txt'"
ok "and a code isn't taken once it's done" "[ \$(curl -s -o /dev/null -w '%{http_code}' -H 'Authorization: Bearer $TOK' -d '{\"code\":\"x\"}' http://127.0.0.1:$PORT/api/signin/code) = 400 ]"
api /api/signin '{"agent":"claude"}' >/dev/null
for i in $(seq 1 40); do api /api/signin | grep -q '"needs_code":true' && break; sleep 0.25; done
api /api/signin/code '{"code":"WRONG#ST1"}' >/dev/null
for i in $(seq 1 40); do api /api/signin | grep -q '"state":"failed"' && break; sleep 0.25; done
ok "a wrong code: said, with why" "api /api/signin | grep -q 'Signing in to Claude Code didn.t finish (Invalid authorization code)'"
api /api/signin '{"agent":"codex"}' >/dev/null
for i in $(seq 1 40); do api /api/signin | grep -q '"code":"WXYZ-1234"' && break; sleep 0.25; done
ok "Codex: its device code, and where to type it" "api /api/signin | python3 -c \"import json,sys; o=json.load(sys.stdin); sys.exit(0 if o['agent']=='codex' and o['code']=='WXYZ-1234' and o['url']=='https://auth.openai.com/codex/device' and not o['needs_code'] else 1)\""
for i in $(seq 1 40); do api /api/signin | grep -q '"state":"done"' && break; sleep 0.25; done
ok "and when it's done, said, with the account" "api /api/signin | grep -q 'Codex is signed in as me@example.com (ChatGPT Plus).'"
cat > "$T/sipage.py" <<PY
from playwright.sync_api import sync_playwright
with sync_playwright() as p:
    b = p.chromium.launch(); pg = b.new_page(viewport={"width": 420, "height": 860})
    pg.goto("http://127.0.0.1:$PORT/?t=$TOK"); pg.wait_for_selector("[data-si=claude]", timeout=8000)
    pg.click("[data-si=claude]"); pg.wait_for_selector("#sicode", timeout=8000)
    print("LINK", pg.get_attribute("#signin a", "href"))
    pg.fill("#sicode", "GOODCODE#ST1"); pg.click("#sigo")
    for i in range(40):
        pg.wait_for_timeout(500)
        if pg.query_selector("#siwords"): break
        pg.evaluate("held()")
    print("WORDS", pg.inner_text("#siwords")); b.close()
PY
python3 "$T/sipage.py" > "$T/sipage.txt" 2>&1
ok "the remote page: Sign in, its link, the code pasted, and who's signed in" "grep -q 'LINK https://claude.com/cai/oauth/authorize?code=true&fake=manual' '$T/sipage.txt' && grep -q 'WORDS Claude Code is signed in as me@example.com (Claude Max).' '$T/sipage.txt'"
ok "which agent: asked" "[ \$(curl -s -o /dev/null -w '%{http_code}' -H 'Authorization: Bearer $TOK' -d '{\"agent\":\"gemini\"}' http://127.0.0.1:$PORT/api/signin) = 400 ]"
kill -TERM $SPID; wait $SPID 2>/dev/null
unset FAKE_SIGNIN_CODE FAKE_SIGNIN_MS
# --- one background task stopped (roadmap 56b): /api/stop_task; it says stopping, then its end says it was stopped; the page's Stop ---
mkdir -p "$T/bgs"
export FAKE_BG=60000 FAKE_STEPS=1; start; unset FAKE_BG FAKE_STEPS
BG=$(api /api/new "{\"folder\":\"$T/bgs\"}" | num id)
api /api/send "{\"id\":$BG,\"text\":\"run the tests in the background\"}" >/dev/null; wait_idle $BG >/dev/null
ok "a task that isn't running: refused" "[ \$(curl -s -o /dev/null -w '%{http_code}' -H 'Authorization: Bearer $TOK' -d '{\"id\":'$BG',\"task\":\"nope\"}' http://127.0.0.1:$PORT/api/stop_task) = 400 ]"
ok "while it runs: listed, with its id" "api '/api/thread?id=$BG' | grep -q '\"id\":\"bg1\"'"
api /api/stop_task "{\"id\":$BG,\"task\":\"bg1\"}" >/dev/null
for i in $(seq 1 40); do said $BG 'A background task was stopped' && break; sleep 0.25; done
ok "stopped: its end said in the thread, and gone from the list" "said $BG 'A background task was stopped: Run the full test suite' && ! api '/api/thread?id=$BG' | grep -q '\"id\":\"bg1\"'"
api /api/send "{\"id\":$BG,\"text\":\"and again\"}" >/dev/null; wait_idle $BG >/dev/null
cat > "$T/stoppage.py" <<PY
from playwright.sync_api import sync_playwright
with sync_playwright() as p:
    b = p.chromium.launch(); pg = b.new_page(viewport={"width": 420, "height": 860})
    pg.goto("http://127.0.0.1:$PORT/?t=$TOK"); pg.wait_for_selector("[data-id='$BG']", timeout=8000); pg.click("[data-id='$BG']"); pg.wait_for_selector("[data-task=bg1]", timeout=8000)
    print("LABEL", pg.get_attribute("[data-task=bg1]", "aria-label"))
    pg.click("[data-task=bg1]"); pg.wait_for_timeout(2500); b.close()
PY
python3 "$T/stoppage.py" > "$T/stoppage.txt" 2>&1
for i in $(seq 1 40); do [ $(api "/api/thread?id=$BG" | grep -o 'A background task was stopped' | wc -l) -ge 2 ] 2>/dev/null && break; sleep 0.25; done
ok "the remote page: Stop beside it, said for a screen reader, and it stops it" "grep -q 'LABEL Stop this background task: Run the full test suite' '$T/stoppage.txt' && [ \$(api '/api/thread?id=$BG' | grep -o 'A background task was stopped' | wc -l) -ge 2 ]"
kill -TERM $SPID; wait $SPID 2>/dev/null
# --- sent to the background (roadmap 95): what Claude Code runs in the foreground, said with the thread; /api/background; the turn goes on; the page's button ---
mkdir -p "$T/fgs"
export FAKE_STEPS=1; start; unset FAKE_STEPS
FG=$(api /api/new "{\"folder\":\"$T/fgs\"}" | num id)
api /api/send "{\"id\":$FG,\"text\":\"run the slow tests in front\"}" >/dev/null
for i in $(seq 1 40); do api "/api/thread?id=$FG" | grep -q '"foreground":{' && break; sleep 0.25; done
ok "in the foreground: said with the thread (not as a background task)" "api '/api/thread?id=$FG' | python3 -c \"import json,sys; o=json.load(sys.stdin); sys.exit(0 if o['foreground']['description']=='Run the slow tests' and not any(x['id']=='bgf' for x in o.get('tasks',[])) else 1)\""
api /api/background "{\"id\":$FG}" >/dev/null
for i in $(seq 1 40); do said $FG 'Sent to the background' && break; sleep 0.25; done
wait_idle $FG >/dev/null
ok "sent for its tool_use_id; said; the turn went on and ended while it runs" "grep -q '\"background_tasks\",\"tool_use_id\":\"tu_fg\"' '$T/fgs/fake_claude_bg.txt' && said $FG 'Sent to the background: Run the slow tests. Claude Code goes on.' && said $FG 'go on in the background' && api '/api/thread?id=$FG' | grep -q '\"id\":\"bgf\"'"
ok "nothing in the foreground: refused" "[ \$(curl -s -o /dev/null -w '%{http_code}' -H 'Authorization: Bearer $TOK' -d '{\"id\":'$FG'}' http://127.0.0.1:$PORT/api/background) = 409 ]"
for i in $(seq 1 40); do said $FG 'A background task finished: Run the slow tests' && break; sleep 0.25; done
ok "its end said after the turn" "said $FG 'A background task finished: Run the slow tests'"
api /api/send "{\"id\":$FG,\"text\":\"run the slow tests in front\"}" >/dev/null
cat > "$T/fgpage.py" <<PY
from playwright.sync_api import sync_playwright
with sync_playwright() as p:
    b = p.chromium.launch(); pg = b.new_page(viewport={"width": 420, "height": 860})
    pg.goto("http://127.0.0.1:$PORT/?t=$TOK"); pg.wait_for_selector("[data-id='$FG']", timeout=8000); pg.click("[data-id='$FG']"); pg.wait_for_selector("#tobg:not(.hide)", timeout=10000)
    print("LABEL", pg.get_attribute("#tobg", "aria-label"))
    pg.click("#tobg"); pg.wait_for_timeout(2500); b.close()
PY
python3 "$T/fgpage.py" > "$T/fgpage.txt" 2>&1
for i in $(seq 1 40); do [ $(api "/api/thread?id=$FG" | grep -o 'Sent to the background' | wc -l) -ge 2 ] 2>/dev/null && break; sleep 0.25; done
ok "the remote page: To background while it runs, said for a screen reader, and it sends it" "grep -q 'LABEL Send to background: Run the slow tests' '$T/fgpage.txt' && [ \$(api '/api/thread?id=$FG' | grep -o 'Sent to the background' | wc -l) -ge 2 ]"
wait_idle $FG >/dev/null
kill -TERM $SPID; wait $SPID 2>/dev/null
# --- Claude Code's status (roadmap 96b): "/status" asks the session (started first) and is never a message; /api/status; said in the thread, its lines kept; the page shows it ---
mkdir -p "$T/sts"
start
ST=$(api /api/new "{\"folder\":\"$T/sts\"}" | num id)
ok "/status: asked, not sent as a message" "api /api/send '{\"id\":'$ST',\"text\":\"/status\"}' | grep -q '\"status\":true'"
for i in $(seq 1 40); do said $ST 'Login method' && break; sleep 0.25; done
ok "its session started; its status said in the thread, sections and rows, its lines kept" "api '/api/thread?id=$ST' | python3 -c \"import json,sys; m=json.load(sys.stdin)['markdown']; sys.exit(0 if '**What the command said:**' in m and 'Claude Code\'s status\n\nSession  \nVersion: 2.1.336  \nSession ID: sess-status  \nLogin method: Claude Max account' in m and 'Environment  \nModel: claude-opus-5-5' in m and '/status' not in m else 1)\""
api /api/status "{\"id\":$ST}" >/dev/null
for i in $(seq 1 40); do [ $(api "/api/thread?id=$ST" | grep -o 'Login method' | wc -l) -ge 2 ] 2>/dev/null && break; sleep 0.25; done
ok "/api/status: said again" "[ \$(api '/api/thread?id=$ST' | grep -o 'Login method' | wc -l) -ge 2 ]"
STX=$(api /api/new "{\"folder\":\"$T/sts\",\"agent\":\"codex\"}" | num id)
ok "a Codex thread: refused, said why" "[ \$(curl -s -o /dev/null -w '%{http_code}' -H 'Authorization: Bearer $TOK' -d '{\"id\":'$STX'}' http://127.0.0.1:$PORT/api/status) = 400 ]"
cat > "$T/stpage.py" <<PY
from playwright.sync_api import sync_playwright
with sync_playwright() as p:
    b = p.chromium.launch(); pg = b.new_page(viewport={"width": 420, "height": 860})
    pg.goto("http://127.0.0.1:$PORT/?t=$TOK"); pg.wait_for_selector("[data-id='$ST']", timeout=8000); pg.click("[data-id='$ST']"); pg.wait_for_selector("#conv", timeout=8000); pg.wait_for_timeout(1500)
    print("CONV", pg.inner_text("#conv").replace("\n", " | ")); b.close()
PY
python3 "$T/stpage.py" > "$T/stpage.txt" 2>&1
ok "the remote page: shown in the thread" "grep -q 'Login method: Claude Max account' '$T/stpage.txt' && grep -q 'Model: claude-opus-5-5' '$T/stpage.txt'"
kill -TERM $SPID; wait $SPID 2>/dev/null
export FAKE_STATUS_FAIL=1; start; unset FAKE_STATUS_FAIL
ST=$(api /api/new "{\"folder\":\"$T/sts\"}" | num id)
api /api/send "{\"id\":$ST,\"text\":\"/status\"}" >/dev/null
for i in $(seq 1 40); do said $ST 'status wasn' && break; sleep 0.25; done
ok "one that fails: said with why" "said $ST 'status wasn.t read: Status is unavailable right now'"
kill -TERM $SPID; wait $SPID 2>/dev/null
# --- Claude Code moved to another folder (roadmap 97b): "/cd" asks the session (started first) and is never a message; a move is the thread's folder, kept; trust asked for, then given from the page ---
rm -rf "$T/cda" "$T/cdb" "$T/cd-untrusted"; mkdir -p "$T/cda" "$T/cdb" "$T/cd-untrusted"
CDB=$(realpath "$T/cdb"); CDU=$(realpath "$T/cd-untrusted")
start
CD=$(api /api/new "{\"folder\":\"$T/cda\"}" | num id)
tf() { api "/api/thread?id=$CD" | python3 -c "import json,sys; print(json.load(sys.stdin).get(sys.argv[1],''))" "$1"; }
ok "/cd: asked, not sent as a message" "api /api/send '{\"id\":'$CD',\"text\":\"/cd $T/cdb\"}' | grep -q '\"cd\":true'"
for i in $(seq 1 40); do said $CD 'Claude Code moved to' && break; sleep 0.25; done
ok "its session started; set_cwd; the move said; the thread's folder from then" "grep -q '\"subtype\":\"set_cwd\",\"path\":\"$T/cdb\"' '$T/cda/fake_claude_cd.txt' && said $CD 'Claude Code moved to $CDB.' && [ \"\$(tf folder)\" = '$CDB' ]"
api /api/send "{\"id\":$CD,\"text\":\"/cd $T/cdb\"}" >/dev/null
for i in $(seq 1 40); do said $CD 'already' && break; sleep 0.25; done
ok "the same folder: said so" "said $CD 'Claude Code is in $CDB already.'"
api /api/cwd "{\"id\":$CD,\"path\":\"$T/nowhere\"}" >/dev/null
for i in $(seq 1 40); do said $CD 'find a directory' && break; sleep 0.25; done
ok "/api/cwd, one that isn't there: Claude Code's why" "said $CD 'Claude Code didn.t move: Couldn.t find a directory at $T/nowhere.'"
ok "trust, with nothing asked: refused" "[ \$(curl -s -o /dev/null -w '%{http_code}' -H 'Authorization: Bearer $TOK' -d '{\"id\":'$CD',\"trust\":true}' http://127.0.0.1:$PORT/api/cwd) = 409 ]"
api /api/cwd "{\"id\":$CD,\"path\":\"$T/cd-untrusted\"}" >/dev/null
for i in $(seq 1 40); do [ -n "$(tf cd_trust)" ] && break; sleep 0.25; done
ok "not trusted: said, naming exactly the folder it named; nothing moved" "said $CD 'Claude Code hasn.t been trusted in $CDU.' && [ \"\$(tf cd_trust)\" = '$CDU' ] && [ \"\$(tf folder)\" = '$CDB' ]"
cat > "$T/cdpage.py" <<PY
from playwright.sync_api import sync_playwright
with sync_playwright() as p:
    b = p.chromium.launch(); pg = b.new_page(viewport={"width": 420, "height": 860})
    pg.goto("http://127.0.0.1:$PORT/?t=$TOK"); pg.wait_for_selector("[data-id='$CD']", timeout=8000); pg.click("[data-id='$CD']"); pg.wait_for_selector("#cdtrust:not(.hide)", timeout=8000)
    print("LABEL", pg.get_attribute("#cdtrust", "aria-label")); pg.click("#cdtrust"); pg.wait_for_timeout(2500)
    print("CONV", pg.inner_text("#conv").replace("\n", " | ")); print("HIDDEN", "hide" in (pg.get_attribute("#cdtrust", "class") or "")); b.close()
PY
python3 "$T/cdpage.py" > "$T/cdpage.txt" 2>&1
ok "the remote page: Trust the folder, named; it moved there, with that trust" "grep -q 'LABEL Trust $CDU and move Claude Code there' '$T/cdpage.txt' && grep -q 'Claude Code moved to $CDU.' '$T/cdpage.txt' && grep -q 'HIDDEN True' '$T/cdpage.txt' && grep -q '\"trust_accepted\":true,\"trusted_directory\":\"$CDU\"' '$T/cdb/fake_claude_cd.txt' && [ \"\$(tf folder)\" = '$CDU' ]"
ok "never a message" "! api '/api/thread?id=$CD' | python3 -c \"import json,sys; sys.exit(0 if '/cd /' in json.load(sys.stdin)['markdown'] else 1)\""
CDX=$(api /api/new "{\"folder\":\"$T/cda\",\"agent\":\"codex\"}" | num id)
ok "a Codex thread: refused, said why" "[ \$(curl -s -o /dev/null -w '%{http_code}' -H 'Authorization: Bearer $TOK' -d '{\"id\":'$CDX',\"path\":\"/tmp\"}' http://127.0.0.1:$PORT/api/cwd) = 400 ]"
kill -TERM $SPID; wait $SPID 2>/dev/null
start
ok "after a restart: the thread's folder is the one it moved to" "[ \"\$(tf folder)\" = '$CDU' ]"
kill -TERM $SPID; wait $SPID 2>/dev/null
# --- a model switched in place (roadmap 55b): Claude Code's running session takes set_model, with no restart; one it refuses is said, and the thread stays on the model it had ---
mkdir -p "$T/mip"
rm -f "$T/in.log"; start   # (what the agents are sent: $T/in.log, from here)
MI=$(api /api/new "{\"folder\":\"$T/mip\"}" | num id)
api /api/send "{\"id\":$MI,\"text\":\"hello\"}" >/dev/null; wait_idle $MI >/dev/null
api /api/thread/model "{\"id\":$MI,\"model\":\"sonnet\"}" >/dev/null
for i in $(seq 1 40); do said $MI 'switched to sonnet in place' && break; sleep 0.25; done
ok "a model chosen: set_model to the running session, said" "grep -q '\"subtype\":\"set_model\",\"model\":\"sonnet\"' '$T/in.log' && said $MI 'Claude Code switched to sonnet in place: the session goes on, with no restart.'"
api /api/thread/model "{\"id\":$MI,\"model\":\"nope-1\"}" >/dev/null
for i in $(seq 1 40); do said $MI 'switch to nope-1' && break; sleep 0.25; done
ok "one it refuses: said with why; the thread stays on the model it had" "said $MI 'Claude Code didn.t switch to nope-1: there.s no such model for it.' && api /api/threads | python3 -c \"import json,sys; sys.exit(0 if [t for t in json.load(sys.stdin) if t['id']==$MI][0].get('model')=='sonnet' else 1)\""
api /api/send "{\"id\":$MI,\"text\":\"and now\"}" >/dev/null; wait_idle $MI >/dev/null
ok "no restart: one initialize, and the next message in the same session" "[ \$(grep -c '\"subtype\":\"initialize\"' '$T/in.log') = 1 ] && grep -q 'and now' '$T/in.log'"
kill -TERM $SPID; wait $SPID 2>/dev/null
# --- MCP servers fixed from here (roadmap 54b): which and how in the thread; a sign-in's page shown, its last address pasted back; started again from the page ---
mkdir -p "$T/mcpf"
export FAKE_MCP=1 FAKE_MCP_NEEDS_CALLBACK=1; start; unset FAKE_MCP FAKE_MCP_NEEDS_CALLBACK
MF=$(api /api/new "{\"folder\":\"$T/mcpf\"}" | num id)
api /api/send "{\"id\":$MF,\"text\":\"hello\"}" >/dev/null; wait_idle $MF >/dev/null
ok "which, and how, in the thread" "api '/api/thread?id=$MF' | python3 -c \"import json,sys; m=json.load(sys.stdin)['mcp']; sys.exit(0 if [(x['name'],x['state']) for x in m]==[('github','needs-signin'),('db','failed')] else 1)\""
api /api/mcp_fix "{\"id\":$MF,\"server\":\"github\",\"what\":\"signin\"}" >/dev/null
for i in $(seq 1 40); do api "/api/thread?id=$MF" | grep -q '"link"' && break; sleep 0.25; done
ok "a sign-in: its page shown (not opened here), and how to finish it" "api '/api/thread?id=$MF' | grep -q 'github.com/login/oauth/authorize' && said $MF 'paste that page.s address back here'"
sleep 4
ok "and not connected by itself" "! said $MF 'github is connected now'"
api /api/mcp_fix "{\"id\":$MF,\"server\":\"github\",\"what\":\"callback\",\"url\":\"http://localhost:54321/callback?code=GOOD&state=S1\"}" >/dev/null
for i in $(seq 1 60); do said $MF 'github is connected now' && break; sleep 0.25; done
ok "its last address pasted back: connected, said; no longer listed" "said $MF 'The MCP server github is connected now' && api '/api/thread?id=$MF' | python3 -c \"import json,sys; sys.exit(0 if [x['name'] for x in json.load(sys.stdin).get('mcp',[])]==['db'] else 1)\""
cat > "$T/mcppage.py" <<PY
from playwright.sync_api import sync_playwright
with sync_playwright() as p:
    b = p.chromium.launch(); pg = b.new_page(viewport={"width": 420, "height": 860})
    pg.goto("http://127.0.0.1:$PORT/?t=$TOK"); pg.wait_for_selector("[data-id='$MF']", timeout=8000); pg.click("[data-id='$MF']")
    pg.wait_for_selector("[data-mcp=restart][data-srv=db]", timeout=8000); print("BOX", pg.inner_text("#mcpfix").replace("\n", " | "))
    pg.click("[data-mcp=restart][data-srv=db]"); pg.wait_for_timeout(5000); b.close()
PY
python3 "$T/mcppage.py" > "$T/mcppage.txt" 2>&1
grep -qE "BOX The MCP server db didn.{1,3}t start (\\|  )?\\| Start it again Turn it off for this session" "$T/mcppage.txt" || sed "s/^/    page: /" "$T/mcppage.txt" | tail -6
for i in $(seq 1 40); do said $MF 'db is connected now' && break; sleep 0.25; done
ok "the remote page: the server, its fixes; Start it again, then connected" "grep -qE 'BOX The MCP server db didn.{1,3}t start (\\|  )?\\| Start it again Turn it off for this session' '$T/mcppage.txt' && said $MF 'The MCP server db is connected now'"
ok "what isn't a fix: refused" "[ \$(curl -s -o /dev/null -w '%{http_code}' -H 'Authorization: Bearer $TOK' -d '{\"id\":'$MF',\"server\":\"db\",\"what\":\"explode\"}' http://127.0.0.1:$PORT/api/mcp_fix) = 400 ]"
kill -TERM $SPID; wait $SPID 2>/dev/null
# --- the mode switched in place (roadmap 57b): Claude Code's running session takes set_permission_mode; Codex's next turn/start carries the policy; the page's picker ---
mkdir -p "$T/mdc" "$T/mdx"
rm -f "$T/in.log"; start
MC=$(api /api/new "{\"folder\":\"$T/mdc\"}" | num id)
api /api/send "{\"id\":$MC,\"text\":\"hello\"}" >/dev/null; wait_idle $MC >/dev/null
ok "the thread says its mode and those to switch to" "api '/api/thread?id=$MC' | python3 -c \"import json,sys; t=json.load(sys.stdin); sys.exit(0 if t['mode']=='acceptEdits' and t['modes']==['default','acceptEdits','plan','bypassPermissions','auto'] else 1)\""
api /api/thread/mode "{\"id\":$MC,\"mode\":\"default\"}" >/dev/null
for i in $(seq 1 40); do said $MC 'in default mode now' && break; sleep 0.25; done
ok "a mode chosen: set_permission_mode to the running session, said" "grep -q '\"subtype\":\"set_permission_mode\",\"mode\":\"default\"' '$T/in.log' && said $MC 'Claude Code is in default mode now, in place: the session goes on, with no restart.'"
ok "one that isn't a mode: refused" "[ \$(curl -s -o /dev/null -w '%{http_code}' -H 'Authorization: Bearer $TOK' -d '{\"id\":'$MC',\"mode\":\"yolo\"}' http://127.0.0.1:$PORT/api/thread/mode) = 400 ]"
cat > "$T/modepage.py" <<PY
from playwright.sync_api import sync_playwright
with sync_playwright() as p:
    b = p.chromium.launch(); pg = b.new_page(viewport={"width": 420, "height": 860})
    pg.goto("http://127.0.0.1:$PORT/?t=$TOK"); pg.wait_for_selector("[data-id='$MC']", timeout=8000); pg.click("[data-id='$MC']")
    pg.wait_for_selector("#modesel", timeout=8000); print("SEL", pg.eval_on_selector("#modesel", "s => s.value + ' | ' + [...s.options].map(o => o.text).join(',')"), "LABEL", pg.inner_text("label[for=modesel]"))
    pg.select_option("#modesel", "plan"); pg.wait_for_timeout(3000); b.close()
PY
python3 "$T/modepage.py" > "$T/modepage.txt" 2>&1
for i in $(seq 1 40); do said $MC 'in plan mode now' && break; sleep 0.25; done
ok "the remote page: the mode, named, and picked from there" "grep -q 'SEL default | default,accept edits,plan,bypass permissions,auto LABEL Mode' '$T/modepage.txt' && said $MC 'Claude Code is in plan mode now'"
api /api/send "{\"id\":$MC,\"text\":\"and now\"}" >/dev/null; wait_idle $MC >/dev/null
ok "no restart: one initialize, and the next message in the same session" "[ \$(grep -c '\"subtype\":\"initialize\"' '$T/in.log') = 1 ] && grep -q 'and now' '$T/in.log'"
MX=$(api /api/new "{\"folder\":\"$T/mdx\",\"agent\":\"codex\"}" | num id)
api /api/send "{\"id\":$MX,\"text\":\"edit the file\"}" >/dev/null; wait_idle $MX >/dev/null
api /api/thread/mode "{\"id\":$MX,\"mode\":\"read-only\"}" >/dev/null
api /api/send "{\"id\":$MX,\"text\":\"look again\"}" >/dev/null; wait_idle $MX >/dev/null
ok "Codex: said at once; its next turn/start carries the policy" "said $MX 'Codex works in read-only mode from your next message' && grep -q '\"sandboxPolicy\":{\"type\":\"readOnly\"}' '$T/mdx/fake_codex_log.txt'"
kill -TERM $SPID; wait $SPID 2>/dev/null
# --- a background task's output (roadmap 60b): asked from here; the thread's "task_output" has the end of it; asked again, what it wrote since; the page's Output ---
mkdir -p "$T/tout"
export FAKE_BG=60000; start; unset FAKE_BG
TO=$(api /api/new "{\"folder\":\"$T/tout\"}" | num id)
api /api/send "{\"id\":$TO,\"text\":\"run the tests in the background\"}" >/dev/null; wait_idle $TO >/dev/null
api /api/task_output "{\"id\":$TO,\"task\":\"bg1\"}" >/dev/null
for i in $(seq 1 40); do api "/api/thread?id=$TO" | grep -q '"task_output"' && break; sleep 0.25; done
ok "asked: the end of its output, in the thread" "api '/api/thread?id=$TO' | python3 -c \"import json,sys; o=json.load(sys.stdin)['task_output']; sys.exit(0 if o['task']=='bg1' and o['ok'] and 'PASS test/part1.test.js' in o['output'] and o['running'] and not o['truncated'] else 1)\""
api /api/task_output "{\"id\":$TO,\"task\":\"bg1\"}" >/dev/null
for i in $(seq 1 40); do api "/api/thread?id=$TO" | grep -q 'part2' && break; sleep 0.25; done
ok "asked again: what it wrote since" "api '/api/thread?id=$TO' | grep -q 'PASS test/part2.test.js'"
api /api/task_output "{\"id\":$TO,\"task\":\"zz\"}" >/dev/null
for i in $(seq 1 40); do api "/api/thread?id=$TO" | grep -q 'no shell or Monitor task' && break; sleep 0.25; done
ok "one Claude Code doesn't have: why, said" "api '/api/thread?id=$TO' | python3 -c \"import json,sys; o=json.load(sys.stdin)['task_output']; sys.exit(0 if not o['ok'] and 'no shell or Monitor task' in o['error'] else 1)\""
ok "no task named: refused" "[ \$(curl -s -o /dev/null -w '%{http_code}' -H 'Authorization: Bearer $TOK' -d '{\"id\":'$TO'}' http://127.0.0.1:$PORT/api/task_output) = 400 ]"
cat > "$T/toutpage.py" <<PY
from playwright.sync_api import sync_playwright
with sync_playwright() as p:
    b = p.chromium.launch(); pg = b.new_page(viewport={"width": 420, "height": 860})
    pg.goto("http://127.0.0.1:$PORT/?t=$TOK"); pg.wait_for_selector("[data-id='$TO']", timeout=8000); pg.click("[data-id='$TO']")
    pg.wait_for_selector("[data-tout=bg1]", timeout=8000); print("BTN", pg.get_attribute("[data-tout=bg1]", "aria-label"))
    pg.click("[data-tout=bg1]"); pg.wait_for_selector("#touttext", timeout=8000); first = pg.inner_text("#touttext")
    pg.wait_for_timeout(7500); print("FIRST", first.count("PASS"), "LATER", pg.inner_text("#touttext").count("PASS"), "HEAD", pg.inner_text("#tout").split("\n")[0]); b.close()
PY
python3 "$T/toutpage.py" > "$T/toutpage.txt" 2>&1
ok "the remote page: Output beside it, its output shown, and asked again as it runs" "grep -q 'BTN Show the output of Run the full test suite' '$T/toutpage.txt' && python3 -c \"import re,sys; t=open('$T/toutpage.txt').read(); m=re.search(r'FIRST (\\d+) LATER (\\d+) HEAD (.*)', t); sys.exit(0 if m and int(m.group(2)) > int(m.group(1)) and m.group(3).startswith('Output of Run the full test suite') else 1)\" || { cat '$T/toutpage.txt' | tail -5; false; }"
kill -TERM $SPID; wait $SPID 2>/dev/null
# --- what's in the context, from Claude Code (roadmap 59b): with its session running, /api/context asks it, then says its own count; Codex: c3code's estimate; the page's button ---
mkdir -p "$T/ctxc" "$T/ctxx"
rm -f "$T/in.log"; start
CC=$(api /api/new "{\"folder\":\"$T/ctxc\"}" | num id)
CX=$(api /api/new "{\"folder\":\"$T/ctxx\",\"agent\":\"codex\"}" | num id)
api /api/send "{\"id\":$CC,\"text\":\"hello\"}" >/dev/null; wait_idle $CC >/dev/null
api /api/send "{\"id\":$CX,\"text\":\"edit the file\"}" >/dev/null; wait_idle $CX >/dev/null
ok "asked: Claude Code is asked, the estimate meanwhile" "api '/api/context?id=$CC' | python3 -c \"import json,sys; o=json.load(sys.stdin); sys.exit(0 if o.get('asking') and 'own' not in o else 1)\" && grep -q '\"subtype\":\"get_context_usage\",\"detail\":\"summary\"' '$T/in.log'"
sleep 1
ok "a moment later: its own count" "api '/api/context?id=$CC' | python3 -c \"import json,sys; o=json.load(sys.stdin); sys.exit(0 if o.get('own') and o['markdown'].startswith('**Claude Code\\'s own count: 33k of 1M tokens in use** (3%), on claude-opus-5-5.') and '- github: 9.4k tokens' in o['markdown'] else 1)\""
ok "Codex: c3code's estimate, not asked" "api '/api/context?id=$CX' | python3 -c \"import json,sys; o=json.load(sys.stdin); sys.exit(0 if not o.get('asking') and not o.get('own') and 'Instructions it reads' in o['markdown'] else 1)\""
cat > "$T/ctxpage.py" <<PY
from playwright.sync_api import sync_playwright
with sync_playwright() as p:
    b = p.chromium.launch(); pg = b.new_page(viewport={"width": 420, "height": 860})
    pg.goto("http://127.0.0.1:$PORT/?t=$TOK"); pg.wait_for_selector("[data-id='$CC']", timeout=8000); pg.click("[data-id='$CC']")
    pg.wait_for_timeout(11000)   # (the last count is old: it's asked again)
    pg.click("#ctxbtn"); pg.wait_for_selector("#ctxtext", timeout=8000); print("CTX", pg.inner_text("#ctxtext").replace("\n", " | ")); b.close()
PY
python3 "$T/ctxpage.py" > "$T/ctxpage.txt" 2>&1
ok "the remote page: What's in the context?, Claude Code's own count" "grep -qE 'CTX What.{1,3}s in the context Close.*Claude Code.s own count: 33k of 1M tokens in use \\(3%\\), on claude-opus-5-5\\..*github: 9.4k tokens' '$T/ctxpage.txt' || { tail -3 '$T/ctxpage.txt'; false; }"
kill -TERM $SPID; wait $SPID 2>/dev/null
# --- how much of each plan is used (roadmap 58b): /api/plans asks Claude Code and Codex, each in a short process of its own; said once they answer; the page's Your plans ---
start
api /api/plans >/dev/null
for i in $(seq 1 60); do api /api/plans | grep -q '"asking":false' && break; sleep 0.25; done
ok "asked: each agent's plan, each window, how much is used and when it resets" "api /api/plans | python3 -c \"import json,sys; p={x['agent']:x for x in json.load(sys.stdin)['plans']}; c=p['claude'].get('words',''); x=p['codex'].get('words',''); sys.exit(0 if p['claude']['state']=='said' and c.startswith('Claude Code, on the Max plan:\n- The 5-hour window: 42% used, resets in 2 h 10 min.') and 'Fable, the week: 30% used' in c and x.startswith('Codex, on the Plus plan:\n- The 5-hour window: 12% used, resets in 1 h 5 min.') else 1)\""
ok "asked again within a minute: what they said, not asked again" "api /api/plans | grep -q '\"asking\":false'"
cat > "$T/planspage.py" <<PY
from playwright.sync_api import sync_playwright
with sync_playwright() as p:
    b = p.chromium.launch(); pg = b.new_page(viewport={"width": 420, "height": 860})
    pg.goto("http://127.0.0.1:$PORT/?t=$TOK"); pg.wait_for_selector("#plansbtn", timeout=8000); pg.click("#plansbtn")
    pg.wait_for_function("document.getElementById('plansbox') && document.getElementById('plansbox').innerText.includes('Codex, on the Plus plan')", timeout=12000)
    print("PLANS", pg.inner_text("#plansbox").replace("\n", " | ")); b.close()
PY
python3 "$T/planspage.py" > "$T/planspage.txt" 2>&1
ok "the remote page: Your plans, on the home view" "grep -q 'PLANS Your plans' '$T/planspage.txt' && grep -q 'Claude Code, on the Max plan:' '$T/planspage.txt' && grep -q 'The week: 40% used, resets in 4 days.' '$T/planspage.txt' || { tail -3 '$T/planspage.txt'; false; }"
kill -TERM $SPID; wait $SPID 2>/dev/null
# --- the agents' warnings about their own setup (roadmap 63b): said in the thread, as on the desktop; and on the page ---
mkdir -p "$T/swc" "$T/swx"
export FAKE_WARNINGS=1; start; unset FAKE_WARNINGS
WC=$(api /api/new "{\"folder\":\"$T/swc\"}" | num id)
WX=$(api /api/new "{\"folder\":\"$T/swx\",\"agent\":\"codex\"}" | num id)
api /api/send "{\"id\":$WC,\"text\":\"hello\"}" >/dev/null; wait_idle $WC >/dev/null
api /api/send "{\"id\":$WX,\"text\":\"edit the file\"}" >/dev/null; wait_idle $WX >/dev/null
ok "Claude Code's notices: a low one as it is, a high one as a warning" "said $WC 'Claude Code 2.1.333 is available.' && said $WC 'Claude warns: Your settings.json has an invalid permissions rule and it was skipped.'"
ok "Codex's: its settings (the file, the line), the folders its sandbox can't protect, its safety checks" "said $WX 'Codex.s settings: Unknown key .sandbox_mod. in config (in C:' && said $WX 'line 4). Did you mean' && said $WX 'Codex.s sandbox can.t protect folders' && said $WX 'Codex.s safety checks warn: This thread asked to read files outside the project.' && ! said $WX 'Codex warns: Codex'"
cat > "$T/swpage.py" <<PY
from playwright.sync_api import sync_playwright
with sync_playwright() as p:
    b = p.chromium.launch(); pg = b.new_page(viewport={"width": 420, "height": 860})
    pg.goto("http://127.0.0.1:$PORT/?t=$TOK"); pg.wait_for_selector("[data-id='$WX']", timeout=8000); pg.click("[data-id='$WX']")
    pg.wait_for_timeout(2500); print("CONV", pg.inner_text("#conv").replace("\n", " | ")); b.close()
PY
python3 "$T/swpage.py" > "$T/swpage.txt" 2>&1
ok "the remote page: in the conversation" "grep -q 'safety checks warn: This thread asked to read files outside the project' '$T/swpage.txt' && grep -q 'sandbox can.t protect folders' '$T/swpage.txt'"
kill -TERM $SPID; wait $SPID 2>/dev/null
# --- which hooks run (roadmap 62b): /api/hooks asks the thread's agent, then says its list; the page's button ---
mkdir -p "$T/hkc" "$T/hkx"
start
HC=$(api /api/new "{\"folder\":\"$T/hkc\"}" | num id)
HX=$(api /api/new "{\"folder\":\"$T/hkx\",\"agent\":\"codex\"}" | num id)
ok "no session yet: said" "api '/api/hooks?id=$HC' | grep -q 'send a message first'"
api /api/send "{\"id\":$HC,\"text\":\"hello\"}" >/dev/null; wait_idle $HC >/dev/null
api /api/send "{\"id\":$HX,\"text\":\"edit the file\"}" >/dev/null; wait_idle $HX >/dev/null
ok "asked: Claude Code is asked" "api '/api/hooks?id=$HC' | grep -q '\"asking\":true'"
api "/api/hooks?id=$HX" >/dev/null
sleep 1
ok "a moment later: Claude Code's list" "api '/api/hooks?id=$HC' | python3 -c \"import json,sys; m=json.load(sys.stdin).get('markdown',''); sys.exit(0 if m.startswith('**Claude Code runs 1 hook here** (and some that are off).') and './scripts/check.sh' in m else 1)\""
ok "and Codex's, for the thread: one not trusted yet" "api '/api/hooks?id=$HX' | python3 -c \"import json,sys; m=json.load(sys.stdin).get('markdown',''); sys.exit(0 if m.startswith('**Codex runs 2 hooks here**') and 'not trusted yet' in m else 1)\""
cat > "$T/hookspage.py" <<PY
from playwright.sync_api import sync_playwright
with sync_playwright() as p:
    b = p.chromium.launch(); pg = b.new_page(viewport={"width": 420, "height": 860})
    pg.goto("http://127.0.0.1:$PORT/?t=$TOK"); pg.wait_for_selector("[data-id='$HC']", timeout=8000); pg.click("[data-id='$HC']")
    pg.wait_for_timeout(11000)   # (the last list is old: it's asked again)
    pg.click("#hooksbtn"); pg.wait_for_selector("#hookstext", timeout=8000); print("HOOKS", pg.inner_text("#hookstext").replace("\n", " | ")); b.close()
PY
python3 "$T/hookspage.py" > "$T/hookspage.txt" 2>&1
ok "the remote page: Which hooks run here?, the agent's list" "grep -q 'HOOKS Which hooks run here Close' '$T/hookspage.txt' && grep -q 'Claude Code runs 1 hook here' '$T/hookspage.txt' || { tail -3 '$T/hookspage.txt'; false; }"
# --- what the agent may do here (roadmap 65b): /api/permissions asks the thread's agent, then says its answer; the page's button ---
ok "permissions: asked" "api '/api/permissions?id=$HC' | grep -q '\"asking\":true'"
api "/api/permissions?id=$HX" >/dev/null
sleep 1
ok "permissions: Claude Code's rules, by allow and deny, where each is set" "api '/api/permissions?id=$HC' | python3 -c \"import json,sys; m=json.load(sys.stdin).get('markdown',''); sys.exit(0 if m.startswith('**Claude Code has 2 rules here.**') and '### Never allowed' in m and 'Invalid JSON' in m else 1)\""
ok "permissions: Codex's, the thread's own mode first, then its settings and where" "api '/api/permissions?id=$HX' | python3 -c \"import json,sys; m=json.load(sys.stdin).get('markdown',''); sys.exit(0 if m.startswith('**This thread:** it asks when it needs more than its sandbox allows; its sandbox: writes in the project only.') and 'set in your config' in m else 1)\""
cat > "$T/permspage.py" <<PY
from playwright.sync_api import sync_playwright
with sync_playwright() as p:
    b = p.chromium.launch(); pg = b.new_page(viewport={"width": 420, "height": 860})
    pg.goto("http://127.0.0.1:$PORT/?t=$TOK"); pg.wait_for_selector("[data-id='$HC']", timeout=8000); pg.click("[data-id='$HC']")
    pg.wait_for_timeout(11000)   # (the last answer is old: it's asked again)
    pg.click("#permsbtn"); pg.wait_for_selector("#permstext", timeout=8000); print("PERMS", pg.inner_text("#permstext").replace("\n", " | ")); b.close()
PY
python3 "$T/permspage.py" > "$T/permspage.txt" 2>&1
ok "the remote page: What may the agent do here?, its answer" "grep -q 'PERMS What the agent may do here Close' '$T/permspage.txt' && grep -q 'Claude Code has 2 rules here' '$T/permspage.txt' || { tail -3 '$T/permspage.txt'; false; }"
# --- a rule Claude Code keeps, forgotten (roadmap 83b): /api/permissions lists those kept in a file; one forgotten is out of it, the rest as it was; the thread says it's gone; the page's Forget ---
mkdir -p "$T/hkc/.claude"
printf '{\n  "permissions": {\n    "allow": [\n      "Bash(make:*)",\n      "Bash(ls:*)"\n    ]\n  }\n}\n' > "$T/hkc/.claude/settings.local.json"
sleep 11; api "/api/permissions?id=$HC" >/dev/null; sleep 1
ok "forget: the rules it keeps in a file, listed with where; the session's counted" "api '/api/permissions?id=$HC' | python3 -c \"import json,sys; o=json.load(sys.stdin); r=o.get('rules',[]); sys.exit(0 if {'behavior':'allow','source':'localSettings','rule':'Bash(make:*)','where':\\\"the project's local settings\\\"} in r and any(x['rule']=='Read(./.env)' and x['where']=='your settings' for x in r) and o.get('session_only')==1 else 1)\""
printf '{\n  "permissions": {\n    "allow": [\n      "Bash(ls:*)"\n    ]\n  }\n}\n' > "$T/rf_want.json"
ok "forget: one chosen, out of its file, the rest of it as it was" "api /api/permissions/forget '{\"id\":$HC,\"behavior\":\"allow\",\"source\":\"localSettings\",\"rule\":\"Bash(make:*)\"}' | grep -q 'settings.local.json' && cmp -s '$T/rf_want.json' '$T/hkc/.claude/settings.local.json'"
rf_said() { for i in $(seq 1 40); do said $HC "$1" && return 0; sleep 0.25; done; return 1; }
ok "forget: asked again, the thread says it's gone" "rf_said 'Claude Code no longer has the rule .Bash(make:\*). (allowed without asking): it.s out of the project.s local settings'"
ok "forget: a rule it doesn't keep in a file: refused" "api /api/permissions/forget '{\"id\":$HC,\"behavior\":\"allow\",\"source\":\"session\",\"rule\":\"WebSearch\"}' | grep -q 'no such rule kept in a settings file'"
cat > "$T/rfpage.py" <<PY
from playwright.sync_api import sync_playwright
with sync_playwright() as p:
    b = p.chromium.launch(); pg = b.new_page(viewport={"width": 420, "height": 860})
    pg.goto("http://127.0.0.1:$PORT/?t=$TOK"); pg.wait_for_selector("[data-id='$HC']", timeout=8000); pg.click("[data-id='$HC']")
    pg.wait_for_timeout(11000)   # (the last answer is old: it's asked again)
    pg.click("#permsbtn"); pg.wait_for_selector("#rfbox", timeout=8000); print("RULES", pg.inner_text("#rfbox").replace("\n", " | "))
    pg.click("#rfbox button.cmd"); pg.wait_for_timeout(1500); print("AFTER", pg.inner_text("#rfbox").replace("\n", " | ")); b.close()
PY
python3 "$T/rfpage.py" > "$T/rfpage.txt" 2>&1
ok "the remote page: the rules it keeps, each to forget; one forgotten" "grep -q 'RULES Forget a rule it keeps | Allowed: Bash(ls:\*) · the project.s local settings Forget' '$T/rfpage.txt' && grep -q 'AFTER .*Taken out of .*settings.local.json' '$T/rfpage.txt' && grep -q '\"allow\": \[\]' '$T/hkc/.claude/settings.local.json' || { tail -3 '$T/rfpage.txt'; cat '$T/hkc/.claude/settings.local.json'; false; }"
rm -rf "$T/hkc/.claude"
# --- why Claude Code didn't start, from Claude Code (roadmap 84): its words and the fix; a conversation it no longer has, forgotten, the next message a new one ---
mkdir -p "$T/sfa" "$T/sfb"
echo cwd_unavailable > "$T/sfa/fake_startup_failure"
SFA=$(api /api/new "{\"folder\":\"$T/sfa\"}" | num id)
SFB=$(api /api/new "{\"folder\":\"$T/sfb\"}" | num id)
api /api/send "{\"id\":$SFA,\"text\":\"hello\"}" >/dev/null; wait_idle $SFA >/dev/null; sleep 1
ok "it didn't start: Claude Code's words (asked for), and the fix" "said $SFA \"Claude Code didn't start: The current directory no longer exists\" && said $SFA 'The thread.s folder is gone, or can.t be read' && ! said $SFA 'Stopped in'"
api /api/send "{\"id\":$SFB,\"text\":\"hello\"}" >/dev/null; wait_idle $SFB >/dev/null
kill -TERM $SPID; wait $SPID 2>/dev/null
echo resume_old > "$T/sfb/fake_startup_failure"; rm -f "$T/sfb/fake_claude_args.txt"
start
api /api/send "{\"id\":$SFB,\"text\":\"again\"}" >/dev/null; wait_idle $SFB >/dev/null; sleep 1
ok "a conversation it no longer has (the words before 2.1.334): said, and forgotten" "said $SFB 'No conversation found with session ID: sess-fake' && said $SFB 'Your next message starts a new one' && python3 -c \"import json; j=json.load(open('$T/data/index.json')); t=[x for x in j['threads'] if x.get('folder')=='$T/sfb'][0]; assert t.get('session','')=='', t\""
rm -f "$T/sfb/fake_startup_failure"
api /api/send "{\"id\":$SFB,\"text\":\"third\"}" >/dev/null; wait_idle $SFB >/dev/null
ok "the next message: a new conversation, and it answers" "grep -q -- '--resume' '$T/sfb/fake_claude_args.txt' && tail -1 '$T/sfb/fake_claude_args.txt' | grep -vq -- '--resume' && said $SFB 'Done in'"
kill -TERM $SPID; wait $SPID 2>/dev/null
# --- how full, by Claude Code's own measure (roadmap 85b): asked after each turn, kept for the thread (saved too), said in its JSON and the list's; the page says it ---
mkdir -p "$T/cfl"
echo "340000 400000 367000" > "$T/cfl/fake_context"
start
CF=$(api /api/new "{\"folder\":\"$T/cfl\"}" | num id)
api /api/send "{\"id\":$CF,\"text\":\"hello\"}" >/dev/null; wait_idle $CF >/dev/null
cfx() { for i in $(seq 1 40); do api "/api/thread?id=$CF" | grep -q '"context"' && break; sleep 0.25; done; api "/api/thread?id=$CF"; }
ok "how full: Claude Code's window and where it compacts, in the thread's JSON; near it, it will compact soon" "cfx | python3 -c \"import json,sys; c=json.load(sys.stdin)['context']; sys.exit(0 if c['used']==340000 and c['window']==400000 and c['percent']==85 and c['compacts_at']==92 and c['words']=='Context 85% · compacts at 92%' and c['full']==2 and 'compact it by itself soon' in c['full_words'] else 1)\" || { cfx | head -c 400; false; }"
ok "how full: in the list too, and kept in the index" "api /api/threads | python3 -c \"import json,sys; t=[x for x in json.load(sys.stdin) if x['id']==$CF][0]; sys.exit(0 if t['context']['percent']==85 else 1)\" && python3 -c \"import json; t=[x for x in json.load(open('$T/data/index.json'))['threads'] if x.get('folder')=='$T/cfl'][0]; assert t['ctx_window']==400000 and t['ctx_compact']==367000, t\""
cat > "$T/cfpage.py" <<PY
from playwright.sync_api import sync_playwright
with sync_playwright() as p:
    b = p.chromium.launch(); pg = b.new_page(viewport={"width": 420, "height": 860})
    pg.goto("http://127.0.0.1:$PORT/?t=$TOK"); pg.wait_for_selector("[data-id='$CF']", timeout=8000); pg.click("[data-id='$CF']")
    pg.wait_for_function("document.getElementById('fill').textContent.length > 0", timeout=8000)
    print("FILL", pg.inner_text("#fill")); b.close()
PY
python3 "$T/cfpage.py" > "$T/cfpage.txt" 2>&1
ok "the remote page: how full, and that it will compact soon" "grep -q 'FILL Context 85% · compacts at 92% — Claude Code will compact it by itself soon' '$T/cfpage.txt' || { tail -3 '$T/cfpage.txt'; false; }"
echo "330000 400000 -1" > "$T/cfl/fake_context"
api /api/send "{\"id\":$CF,\"text\":\"more\"}" >/dev/null; wait_idle $CF >/dev/null
for i in $(seq 1 40); do api "/api/thread?id=$CF" | grep -q '"used":330000' && break; sleep 0.25; done
kill -TERM $SPID; wait $SPID 2>/dev/null
start
ok "auto-compact off: it won't compact, getting full at 80%; kept over a restart" "api '/api/thread?id=$CF' | python3 -c \"import json,sys; c=json.load(sys.stdin)['context']; sys.exit(0 if c['used']==330000 and c.get('wont_compact') and 'compacts_at' not in c and c['words']==\\\"Context 83% · won't compact\\\" and c['full']==1 else 1)\" || { api '/api/thread?id=$CF' | grep -o '\"context\".\{0,300\}'; false; }"
rm -f "$T/cfl/fake_context"
kill -TERM $SPID; wait $SPID 2>/dev/null
# --- where Claude Code compacts, chosen for a thread (roadmap 86b): the choices in its JSON; off at once; a window as its session resumes, in one --settings; kept; the page's select ---
mkdir -p "$T/ccp"
start
CP=$(api /api/new "{\"folder\":\"$T/ccp\"}" | num id)
api /api/send "{\"id\":$CP,\"text\":\"hello\"}" >/dev/null; wait_idle $CP >/dev/null; sleep 1
cpx() { api "/api/thread?id=$CP" | python3 -c "import json,sys; t=json.load(sys.stdin); c=t.get('context',{}); print(t.get('compact'), c.get('window'), c.get('compacts_at'), c.get('wont_compact'))"; }
ok "where it compacts: the choices in the thread's JSON, its own setting chosen" "api '/api/thread?id=$CP' | python3 -c \"import json,sys; t=json.load(sys.stdin); sys.exit(0 if t['compact']=='' and t['compact_words']==\\\"Claude Code's own setting\\\" and [c['value'] for c in t['compact_choices']]==['','200000','300000','400000','600000','auto','off'] else 1)\""
ok "where it compacts: a choice it doesn't take, refused" "api /api/thread/compact '{\"id\":$CP,\"compact\":\"5000\"}' | grep -q 'at least 100000'"
ok "off: to the running session at once, said; it won't compact" "api /api/thread/compact '{\"id\":$CP,\"compact\":\"off\"}' | grep -q ok && for i in \$(seq 1 40); do [ \"\$(cpx)\" = 'off 1000000 None True' ] && break; sleep 0.25; done && [ \"\$(cpx)\" = 'off 1000000 None True' ] && grep -q '\"autoCompactEnabled\":false' '$T/ccp/fake_claude_flags.txt' && said $CP 'Auto-compact is off for this thread now' || { cpx; false; }"
ok "a window: its session resumes with it, in one --settings, said" "api /api/thread/compact '{\"id\":$CP,\"compact\":\"300000\"}' | grep -q ok && said $CP 'Where Claude Code compacts: a 300K window. Its session resumes with it on your next message.' && api /api/send '{\"id\":$CP,\"text\":\"more\"}' >/dev/null && wait_idle $CP && for i in \$(seq 1 40); do [ \"\$(cpx)\" = '300000 300000 89 None' ] && break; sleep 0.25; done && [ \"\$(cpx)\" = '300000 300000 89 None' ] && tail -1 '$T/ccp/fake_claude_args.txt' | grep -q 'autoCompactWindow\":300000' && tail -1 '$T/ccp/fake_claude_args.txt' | grep -q -- '--resume' && [ \$(tail -1 '$T/ccp/fake_claude_args.txt' | grep -o -- '--settings' | wc -l) -eq 1 ] || { cpx; tail -1 '$T/ccp/fake_claude_args.txt'; false; }"
ok "kept with the thread" "python3 -c \"import json; t=[x for x in json.load(open('$T/data/index.json'))['threads'] if x.get('folder')=='$T/ccp'][0]; assert t['compact']=='300000', t\""
cat > "$T/cppage.py" <<PY
from playwright.sync_api import sync_playwright
with sync_playwright() as p:
    b = p.chromium.launch(); pg = b.new_page(viewport={"width": 420, "height": 860})
    pg.goto("http://127.0.0.1:$PORT/?t=$TOK"); pg.wait_for_selector("[data-id='$CP']", timeout=8000); pg.click("[data-id='$CP']")
    pg.wait_for_selector("#cmpsel", timeout=8000)
    print("OPTS", " | ".join(pg.eval_on_selector_all("#cmpsel option", "os => os.map(o => (o.selected ? '*' : '') + o.textContent)")))
    pg.select_option("#cmpsel", "auto"); pg.wait_for_timeout(1500); b.close()
PY
python3 "$T/cppage.py" > "$T/cppage.txt" 2>&1
ok "the remote page: where it compacts, to choose; one chosen" "grep -q 'OPTS Claude Code.s own setting | A 200K window | \*A 300K window | A 400K window | A 600K window | The window tuned for the model | Auto-compact off' '$T/cppage.txt' && api '/api/thread?id=$CP' | grep -q '\"compact\":\"auto\"' || { tail -3 '$T/cppage.txt'; false; }"
kill -TERM $SPID; wait $SPID 2>/dev/null
# --- Fast, chosen for a thread (roadmap 89b): POST /api/thread/fast; Claude Code's session resumes with it, in one --settings, and says it's on; Codex's next turn asks for its tier, and it says it; kept; others refused; the page's button ---
mkdir -p "$T/fp" "$T/fx" "$T/fg"
start
FP=$(api /api/new "{\"folder\":\"$T/fp\"}" | num id)
FX=$(api /api/new "{\"folder\":\"$T/fx\",\"agent\":\"codex\"}" | num id)
FG=$(api /api/new "{\"folder\":\"$T/fg\",\"agent\":\"grok\"}" | num id)
api /api/send "{\"id\":$FP,\"text\":\"hello\"}" >/dev/null; wait_idle $FP >/dev/null; sleep 1
fxdone() { for i in $(seq 1 60); do api "/api/thread?id=$FX" | grep -q '"busy":false' && return 0; api "/api/thread?id=$FX" | grep -q '"approval"' && api /api/approve "{\"id\":$FX,\"choice\":0}" >/dev/null; sleep 0.3; done; return 1; }   # (the stand-in Codex asks to run a command, then to edit)
fpx() { api "/api/thread?id=$1" | python3 -c "import json,sys; t=json.load(sys.stdin); print(t.get('fast'), t.get('fast_on', False))"; }
ok "Fast: in the thread's JSON, left to the agent" "[ \"\$(fpx $FP)\" = '0 False' ] && [ \"\$(fpx $FX)\" = '0 False' ]"
ok "Fast: refused for an agent that has none, and for a choice it doesn't take" "api /api/thread/fast '{\"id\":$FG,\"fast\":true}' | grep -q \"Fast is Claude Code's and Codex's.\" && api /api/thread/fast '{\"id\":$FP,\"fast\":5}' | grep -q 'true or false'"
ok "Claude Code: chosen, said; its session resumes with it, in one --settings; it says it's on" "api /api/thread/fast '{\"id\":$FP,\"fast\":true}' | grep -q ok && said $FP \"Fast is on for this thread. Claude Code's session resumes with it on your next message.\" && api /api/send '{\"id\":$FP,\"text\":\"more\"}' >/dev/null && wait_idle $FP && for i in \$(seq 1 40); do said $FP 'Fast is on: Claude Code runs in fast mode.' && break; sleep 0.25; done && [ \"\$(fpx $FP)\" = '1 True' ] && tail -1 '$T/fp/fake_claude_args.txt' | grep -q 'fastMode' && tail -1 '$T/fp/fake_claude_args.txt' | grep -q -- '--resume' && [ \$(tail -1 '$T/fp/fake_claude_args.txt' | grep -o -- '--settings' | wc -l) -eq 1 ] || { fpx $FP; tail -1 '$T/fp/fake_claude_args.txt'; false; }"
ok "Codex: its turns ask for its fast tier; it says it runs fast" "api /api/thread/fast '{\"id\":$FX,\"fast\":1}' | grep -q ok && said $FX 'Fast is on for this thread, from your next message.' && api /api/send '{\"id\":$FX,\"text\":\"hello\"}' >/dev/null && fxdone && for i in \$(seq 1 40); do said $FX 'Fast is on: Codex runs at its fast tier.' && break; sleep 0.25; done && grep '\"turn/start\"' '$T/fx/fake_codex_log.txt' | grep -q '\"serviceTier\":\"priority\"' && [ \"\$(fpx $FX)\" = '1 True' ] || { fpx $FX; false; }"
ok "Codex: turned off, its next turn asks for the default tier, and it's off" "api /api/thread/fast '{\"id\":$FX,\"fast\":false}' | grep -q ok && said $FX 'Fast is off for this thread: Codex runs at standard speed from your next message.' && api /api/send '{\"id\":$FX,\"text\":\"slower\"}' >/dev/null && fxdone && for i in \$(seq 1 40); do [ \"\$(fpx $FX)\" = '2 False' ] && break; sleep 0.25; done && grep '\"turn/start\"' '$T/fx/fake_codex_log.txt' | tail -1 | grep -q '\"serviceTier\":\"default\"' || { fpx $FX; false; }"
ok "kept with the thread" "python3 -c \"import json; t=[x for x in json.load(open('$T/data/index.json'))['threads'] if x.get('folder')=='$T/fp'][0]; assert t['fast']==1, t\""
cat > "$T/fppage.py" <<PY
from playwright.sync_api import sync_playwright
with sync_playwright() as p:
    b = p.chromium.launch(); pg = b.new_page(viewport={"width": 420, "height": 860})
    pg.goto("http://127.0.0.1:$PORT/?t=$TOK"); pg.wait_for_selector("[data-id='$FP']", timeout=8000); pg.click("[data-id='$FP']")
    pg.wait_for_selector("#fast:not([hidden])", timeout=8000)
    print("FAST", pg.text_content("#fast"), pg.get_attribute("#fast", "aria-pressed"))
    pg.click("#fast"); pg.wait_for_timeout(1500)
    print("AFTER", pg.text_content("#fast"), pg.get_attribute("#fast", "aria-pressed")); b.close()
PY
python3 "$T/fppage.py" > "$T/fppage.txt" 2>&1
ok "the remote page: Fast, shown pressed; pressed again, it's off" "grep -q 'FAST Fast true' '$T/fppage.txt' && grep -q 'AFTER Fast false' '$T/fppage.txt' && [ \"\$(fpx $FP)\" = '2 False' ] || { tail -3 '$T/fppage.txt'; fpx $FP; false; }"
kill -TERM $SPID; wait $SPID 2>/dev/null
# --- Another model when Claude's fails (roadmap 90b): GET and POST /api/claude/fallback (the owner's); with none, a failed model's turn says where to choose one; chosen on the remote page; the next session starts with --fallback-model, the switch is said and the turn's line names the model it ran on; kept ---
mkdir -p "$T/fb"
FAKE_FAIL_MODEL=claude-gone-1 start
FB=$(api /api/new "{\"folder\":\"$T/fb\"}" | num id)
api /api/thread/model "{\"id\":$FB,\"model\":\"claude-gone-1\"}" >/dev/null
ok "fallback: none set, and Claude's models to choose" "api /api/claude/fallback | python3 -c \"import json,sys; o=json.load(sys.stdin); assert o['fallback']=='' and any(m['value']=='sonnet' for m in o['models']), o\""
api /api/send "{\"id\":$FB,\"text\":\"hello\"}" >/dev/null; wait_idle $FB >/dev/null; sleep 1
ok "fallback: none set, the turn's model failed, and it says where to choose another" "said $FB 'Its model failed. Another model can take a turn whose model fails' && ! grep -q -- '--fallback-model' '$T/fb/fake_claude_args.txt' || { api \"/api/thread?id=$FB\" | tail -c 900; false; }"
ok "fallback: refused for someone not the owner, and for a choice it doesn't take" "as $TA /api/claude/fallback '{\"fallback\":\"sonnet\"}' | grep -q 'owner' && api /api/claude/fallback '{\"fallback\":\"a b\"}' | grep -q 'one of Claude Code'"
cat > "$T/fbpage.py" <<PY
from playwright.sync_api import sync_playwright
with sync_playwright() as p:
    b = p.chromium.launch(); pg = b.new_page(viewport={"width": 420, "height": 860})
    pg.goto("http://127.0.0.1:$PORT/?t=$TOK"); pg.wait_for_selector("[data-id='$FB']", timeout=8000); pg.click("[data-id='$FB']")
    pg.wait_for_selector("#fbsel", timeout=8000)
    print("OPTS", "|".join(pg.eval_on_selector_all("#fbsel option", "os => os.map(o => o.textContent)")), pg.input_value("#fbsel"))
    pg.select_option("#fbsel", "sonnet"); pg.wait_for_timeout(1500)
    print("SAID", pg.text_content("#sidesay")); print("NOW", pg.input_value("#fbsel")); b.close()
PY
python3 "$T/fbpage.py" > "$T/fbpage.txt" 2>&1
ok "the remote page: beside the model, None (chosen) and Claude's models; chosen, said" "grep -q 'OPTS None: the turn stops|Go on with Opus|.*Go on with Sonnet' '$T/fbpage.txt' && grep -q 'SAID When Claude.s model fails (unavailable, not allowed, overloaded), a turn goes on with Sonnet.' '$T/fbpage.txt' && grep -q 'NOW sonnet' '$T/fbpage.txt' || { cat '$T/fbpage.txt' | tail -5; false; }"
kill -TERM $SPID; wait $SPID 2>/dev/null
FAKE_FAIL_MODEL=claude-gone-1 start
ok "fallback: kept with the server's settings" "api /api/claude/fallback | grep -q '\"fallback\":\"sonnet\"' && python3 -c \"import json; assert json.load(open('$T/data/index.json'))['claude_fallback']=='sonnet'\""
api /api/send "{\"id\":$FB,\"text\":\"again\"}" >/dev/null; wait_idle $FB >/dev/null; sleep 1
ok "fallback: the next session starts with it; the switch said, for that turn; its line names the model" "tail -1 '$T/fb/fake_claude_args.txt' | grep -q -- '--fallback-model sonnet' && said $FB 'Switched to sonnet because claude-gone-1 is not available. Only for this turn: your next message tries claude-gone-1 first.' && said $FB 'on sonnet' || { tail -1 '$T/fb/fake_claude_args.txt'; api \"/api/thread?id=$FB\" | tail -c 900; false; }"
kill -TERM $SPID; wait $SPID 2>/dev/null
# --- What Claude Code did to the repository (roadmap 91b): said in the thread once, from the tool's gitOperation; the thread's JSON gives the last it did, with when; kept; the remote page shows it beneath the title ---
mkdir -p "$T/gd"
start
GD=$(api /api/new "{\"folder\":\"$T/gd\"}" | num id)
api /api/send "{\"id\":$GD,\"text\":\"please commit and push\"}" >/dev/null; wait_idle $GD >/dev/null; sleep 1
gdj() { api "/api/thread?id=$GD" | python3 -c "import json,sys; t=json.load(sys.stdin); g=t.get('git_did') or {}; print(g.get('words'), g.get('at', 0) > 1700000000, json.dumps(t).count('Claude Code committed') - 1)"; }
ok "said in the thread once; the thread's JSON gives the last it did, with when" "said $GD 'Claude Code committed fc86089 on main and pushed main.' && [ \"\$(gdj)\" = 'Claude Code committed fc86089 on main and pushed main. True 1' ] || { gdj; false; }"
cat > "$T/gdpage.py" <<PY
from playwright.sync_api import sync_playwright
with sync_playwright() as p:
    b = p.chromium.launch(); pg = b.new_page(viewport={"width": 420, "height": 860})
    pg.goto("http://127.0.0.1:$PORT/?t=$TOK"); pg.wait_for_selector("[data-id='$GD']", timeout=8000); pg.click("[data-id='$GD']")
    pg.wait_for_function("document.getElementById('gitdid').textContent.length > 0", timeout=8000)
    print("GITDID", pg.text_content("#gitdid")); b.close()
PY
python3 "$T/gdpage.py" > "$T/gdpage.txt" 2>&1
ok "the remote page: beneath the title, with when" "grep -q 'GITDID Claude Code committed fc86089 on main and pushed main. ([0-9]' '$T/gdpage.txt' || { tail -3 '$T/gdpage.txt'; false; }"
kill -TERM $SPID; wait $SPID 2>/dev/null
start
ok "kept with the thread" "api \"/api/thread?id=$GD\" | grep -q '\"words\":\"Claude Code committed fc86089 on main and pushed main.\"'"
kill -TERM $SPID; wait $SPID 2>/dev/null
# --- a question on the side (roadmap 87b): POST /api/thread/side and "/btw" in /api/send; its session started first; while it works; the answer in the thread, never a message; a second waits; its history; Codex refused; an error said; the page ---
mkdir -p "$T/sdq" "$T/sdx"
rm -f "$T/in.log"; export FAKE_SIDE_MS=1200; SLOW_MS=400 SLOW_STEPS=3 start; unset FAKE_SIDE_MS
SQ=$(api /api/new "{\"folder\":\"$T/sdq\"}" | num id)
SDX=$(api /api/new "{\"folder\":\"$T/sdx\",\"agent\":\"codex\"}" | num id)
sdmd() { api "/api/thread?id=$SQ" | python3 -c "import json,sys; print(json.load(sys.stdin)['markdown'])"; }
ok "its session not running: started, then asked, with no history" "api /api/thread/side '{\"id\":'$SQ',\"question\":\"what word\"}' | grep -q '\"ok\":true' && for i in \$(seq 1 40); do said $SQ 'Side answer to: what word (0 before)' && break; sleep 0.25; done && grep -q '\"subtype\":\"side_question\",\"question\":\"what word\",\"history\":\[\]' '$T/in.log'"
api /api/send "{\"id\":$SQ,\"text\":\"hello\"}" >/dev/null; sleep 1
ok "while it works: /btw in a message asks it on the side" "api /api/send '{\"id\":'$SQ',\"text\":\"/btw and then\"}' | grep -q '\"side\":true'"
ok "a second one waits for the first; a third is refused" "api /api/thread/side '{\"id\":'$SQ',\"question\":\"next one\"}' | grep -q '\"waits\":true' && api /api/thread/side '{\"id\":'$SQ',\"question\":\"one more\"}' | grep -q 'already waiting' && api '/api/thread?id=$SQ' | grep -q '\"side_waiting\":true'"
wait_idle $SQ >/dev/null; for i in $(seq 1 60); do said $SQ 'Side answer to: next one (2 before)' && break; sleep 0.25; done
ok "answered in turn, each with those before as its history" "said $SQ 'Side answer to: and then (1 before)' && said $SQ 'Side answer to: next one (2 before)' && grep 'question\":\"next one\"' '$T/in.log' | grep -q 'Side answer to: and then (1 before)'"
ok "never sent as a message; the turn went on (one result)" "! grep -q '/btw' '$T/in.log' && [ \$(grep '\"and then\"' '$T/in.log' | grep -vc side_question) = 0 ] && [ \$(grep -c '\"type\":\"user\"' '$T/in.log') = 1 ]"
ok "in the thread, set apart: the question and its answer" "sdmd | grep -q '^\*\*On the side\*\* · \*You asked: and then\*' && sdmd | grep -A2 '^\*\*On the side, Claude Code answered:\*\*' | grep -q 'Side answer to: and then' && api '/api/thread?id=$SQ' | python3 -c \"import json,sys; l=json.load(sys.stdin)['side_last']; sys.exit(0 if l['n']==3 and l['ok'] and l['text']=='Side answer to: next one (2 before)' else 1)\""
ok "/btw among Claude Code's commands; Codex's list is its skills alone" "api '/api/commands?id=$SQ' | grep -q '\"name\":\"btw\"' && ! api '/api/commands?id=$SDX' | grep -q '\"name\":\"btw\"'"
ok "a Codex thread: asked Codex on the side (roadmap 94), on a fork it never saves, read-only, after the boundary" "api /api/thread/side '{\"id\":'$SDX',\"question\":\"hi\"}' | grep -q '\"ok\":true' && for i in \$(seq 1 40); do said $SDX 'Codex on the side: hi (apart, 0 before)' && break; sleep 0.25; done && said $SDX 'On the side, Codex answered:' && grep -q '\"ephemeral\":true' '$T/sdx/fake_codex_side.txt' && grep -q '\"sandbox\":\"read-only\"' '$T/sdx/fake_codex_side.txt' && grep -q 'Side conversation boundary' '$T/sdx/fake_codex_side.txt'"
api /api/send "{\"id\":$SDX,\"text\":\"work while I ask\"}" >/dev/null; sleep 1
ok "while Codex works: /btw asks it on the side, with the first as its history; the turn goes on, as its own" "api /api/send '{\"id\":'$SDX',\"text\":\"/btw what is running\"}' | grep -q '\"side\":true' && for i in \$(seq 1 40); do said $SDX 'Codex on the side: what is running (apart, 1 before)' && break; sleep 0.25; done && wait_idle $SDX >/dev/null && said $SDX 'The tests pass.' && ! said $SDX 'rg --files' && [ \$(grep -c '\"thread/unsubscribe\"' '$T/sdx/fake_codex_side.txt') = 2 ]"
ok "an empty question: what to type" "api /api/send '{\"id\":'$SQ',\"text\":\"/btw  \"}' | grep -q 'Type the question after /btw'"
cat > "$T/sdpage.py" <<PY
from playwright.sync_api import sync_playwright
with sync_playwright() as p:
    b = p.chromium.launch(); pg = b.new_page(viewport={"width": 420, "height": 860})
    pg.goto("http://127.0.0.1:$PORT/?t=$TOK"); pg.wait_for_selector("[data-id='$SQ']", timeout=8000); pg.click("[data-id='$SQ']")
    pg.wait_for_function("document.getElementById('conv').textContent.includes('next one')", timeout=8000)
    pg.fill("#box", "/bt"); pg.dispatch_event("#box", "input"); pg.wait_for_timeout(800)
    print("CMDS", " | ".join(pg.eval_on_selector_all("#cmds .cmd b", "bs => bs.map(b => b.textContent)")))
    pg.fill("#box", "/btw from the page"); pg.click("#send")
    pg.wait_for_function("document.getElementById('sidesay').textContent.length > 0", timeout=10000)
    print("SAID", pg.inner_text("#sidesay"))
    print("LIST", "Side answer to: from the page" in pg.inner_text("#conv")); b.close()
PY
python3 "$T/sdpage.py" > "$T/sdpage.txt" 2>&1
ok "the remote page: /btw offered, asked from the box, shown, and said" "grep -q 'CMDS /btw <question>' '$T/sdpage.txt' && grep -q 'SAID Claude Code answered on the side: Side answer to: from the page (3 before)' '$T/sdpage.txt' && grep -q 'LIST True' '$T/sdpage.txt' || { tail -4 '$T/sdpage.txt'; false; }"
kill -TERM $SPID; wait $SPID 2>/dev/null
export FAKE_SIDE_FAIL='side_question: not now'; start; unset FAKE_SIDE_FAIL
ok "its session ended with the server: started again (resumed); an error said" "api /api/thread/side '{\"id\":'$SQ',\"question\":\"again\"}' | grep -q '\"ok\":true' && for i in \$(seq 1 40); do said $SQ 'On the side, no answer:\*\* side_question: not now' && break; sleep 0.25; done && said $SQ 'On the side, no answer:\*\* side_question: not now'"
kill -TERM $SPID; wait $SPID 2>/dev/null
# --- a message while it works (roadmap 61b): into the running turn (Claude Code: priority next; Codex: turn/steer); Codex's turn just ended: the next message ---
mkdir -p "$T/stc" "$T/stx"
rm -f "$T/in.log"; export FAKE_STREAM_MS=400 FAKE_STEPS=3; start; unset FAKE_STREAM_MS FAKE_STEPS
SC=$(api /api/new "{\"folder\":\"$T/stc\"}" | num id)
SX=$(api /api/new "{\"folder\":\"$T/stx\",\"agent\":\"codex\"}" | num id)
api /api/send "{\"id\":$SC,\"text\":\"hello\"}" >/dev/null; sleep 1
ok "Claude: sent while it works, taken" "api /api/send '{\"id\":'$SC',\"text\":\"use port 8080\"}' | grep -q '\"while_working\":true'"
wait_idle $SC >/dev/null
ok "with priority next, said, and answered in that turn" "grep -q '\"priority\":\"next\"' '$T/in.log' && said $SC 'Sent while it works: it takes it at its next step.' && said $SC 'Taking that into account: use port 8080'"
api /api/send "{\"id\":$SX,\"text\":\"work slowly\"}" >/dev/null; sleep 2
api /api/send "{\"id\":$SX,\"text\":\"also the docs\"}" >/dev/null; wait_idle $SX >/dev/null
ok "Codex: turn/steer with its turn's id, taken in that turn" "grep -q '\"method\":\"turn/steer\"' '$T/stx/fake_codex_log.txt' && said $SX 'Taking that into account: also the docs'"
kill -TERM $SPID; wait $SPID 2>/dev/null
export FAKE_CODEX_STEER_FAIL=1; start; unset FAKE_CODEX_STEER_FAIL
api /api/send "{\"id\":$SX,\"text\":\"work slowly\"}" >/dev/null; sleep 2
api /api/send "{\"id\":$SX,\"text\":\"and the tests\"}" >/dev/null; sleep 2; wait_idle $SX >/dev/null
ok "its turn had just ended: said, and it goes as the next message" "said $SX 'That turn had just ended, so it goes as your next message.' && [ \$(grep -c '\"text\":\"and the tests\"' '$T/stx/fake_codex_log.txt') -ge 2 ]"
kill -TERM $SPID; wait $SPID 2>/dev/null
stops; rm -rf "$T"
# --- a message sent while it works, taken back while it waits (roadmap 88b): POST /api/thread/unsteer; in the thread's JSON while it waits; taken back, taken in, too late, said; Codex refused; the page's "Take it back" ---
mkdir -p "$T/usc" "$T/usx"
rm -f "$T/in.log"; SLOW_MS=2000 SLOW_STEPS=4 start
UC=$(api /api/new "{\"folder\":\"$T/usc\"}" | num id)
UX=$(api /api/new "{\"folder\":\"$T/usx\",\"agent\":\"codex\"}" | num id)
us_said() { for i in $(seq 1 40); do said $UC "$1" && return 0; sleep 0.25; done; return 1; }
ok "nothing waits: refused, said why" "api /api/thread/unsteer '{\"id\":'$UC'}' | grep -q 'Nothing to take back'"
api /api/send "{\"id\":$UC,\"text\":\"hello\"}" >/dev/null; sleep 1
api /api/send "{\"id\":$UC,\"text\":\"use port 8080\"}" >/dev/null; sleep 0.5
ok "while it waits: in the thread's JSON; then taken back, by its uuid" "api '/api/thread?id=$UC' | grep -q '\"steer_waiting\":1' && api /api/thread/unsteer '{\"id\":'$UC'}' | grep -q '\"ok\":true' && us_said 'part of the conversation: use port 8080' && grep -q '\"subtype\":\"cancel_async_message\"' '$T/in.log' && grep '\"content\":\"use port 8080\"' '$T/in.log' | grep -q '\"uuid\":\"'"
ok "its text for the message box; none waits now" "api '/api/thread?id=$UC' | python3 -c \"import json,sys; t=json.load(sys.stdin); sys.exit(0 if t['taken_back']=={'n':1,'text':'use port 8080'} and 'steer_waiting' not in t else 1)\""
api /api/send "{\"id\":$UC,\"text\":\"use port 9090\"}" >/dev/null; wait_idle $UC >/dev/null
ok "sent again: taken in, said, and answered in that turn; the one taken back never" "us_said 'Claude Code took in your message: use port 9090' && said $UC 'Taking that into account: use port 9090' && ! said $UC 'Taking that into account: use port 8080'"
ok "a Codex thread: refused, it takes them in at once" "api /api/thread/unsteer '{\"id\":'$UX'}' | grep -q 'Codex takes them in at once'"
api /api/send "{\"id\":$UC,\"text\":\"once more\"}" >/dev/null; sleep 1
api /api/send "{\"id\":$UC,\"text\":\"use port 7070\"}" >/dev/null
cat > "$T/uspage.py" <<PY
from playwright.sync_api import sync_playwright
with sync_playwright() as p:
    b = p.chromium.launch(); pg = b.new_page(viewport={"width": 420, "height": 860})
    pg.goto("http://127.0.0.1:$PORT/?t=$TOK"); pg.wait_for_selector("[data-id='$UC']", timeout=8000); pg.click("[data-id='$UC']")
    pg.wait_for_selector("#unsteer:not(.hide)", timeout=5000)
    print("LABEL", pg.get_attribute("#unsteer", "aria-label"))
    pg.click("#unsteer")
    pg.wait_for_function("document.getElementById('box').value.length > 0", timeout=8000)
    print("BOX", pg.input_value("#box"))
    pg.wait_for_selector("#unsteer.hide", state="attached", timeout=5000)
    print("HIDDEN", True); b.close()
PY
python3 "$T/uspage.py" > "$T/uspage.txt" 2>&1
ok "the remote page: Take it back, while one waits; its text back in the message box" "grep -q 'LABEL Take back the message you sent while it works' '$T/uspage.txt' && grep -q 'BOX use port 7070' '$T/uspage.txt' && grep -q 'HIDDEN True' '$T/uspage.txt' && us_said 'part of the conversation: use port 7070' || { tail -4 '$T/uspage.txt'; false; }"
wait_idle $UC >/dev/null
kill -TERM $SPID; wait $SPID 2>/dev/null
export FAKE_UNSTEER_LATE=1; SLOW_MS=800 SLOW_STEPS=4 start; unset FAKE_UNSTEER_LATE
api /api/send "{\"id\":$UC,\"text\":\"and again\"}" >/dev/null; sleep 1
api /api/send "{\"id\":$UC,\"text\":\"use port 6060\"}" >/dev/null; sleep 0.5
ok "Claude Code had just taken it in: too late, said, and it was answered" "api /api/thread/unsteer '{\"id\":'$UC'}' | grep -q '\"ok\":true' && us_said 'Too late to take it back: Claude Code had just taken it in. use port 6060' && for i in \$(seq 1 80); do said $UC 'Taking that into account: use port 6060' && break; sleep 0.25; done && said $UC 'Taking that into account: use port 6060'"
kill -TERM $SPID; wait $SPID 2>/dev/null
stops; rm -rf "$T"
# --- what's running now (roadmap 66b): a hook while it runs, then the step with its seconds so far, or a Codex command's last line of output; in the thread's JSON and its events; the page says it ---
mkdir -p "$T/rnc" "$T/rnx"
export FAKE_PROGRESS=1 FAKE_STEPS=1; start; unset FAKE_PROGRESS FAKE_STEPS
RC=$(api /api/new "{\"folder\":\"$T/rnc\"}" | num id)
RX=$(api /api/new "{\"folder\":\"$T/rnx\",\"agent\":\"codex\"}" | num id)
api /api/send "{\"id\":$RC,\"text\":\"build it\"}" >/dev/null
api /api/send "{\"id\":$RX,\"text\":\"run the build\"}" >/dev/null
: > "$T/rn.txt"
for i in $(seq 1 30); do api /api/threads >> "$T/rn.txt"; echo >> "$T/rn.txt"; api "/api/thread?id=$RC" | grep -o '"running":"[^"]*"' >> "$T/rn.txt"; sleep 0.5; done
ok "Claude: a hook while it runs" "grep -q 'Running the PreToolUse hook (lint)' '$T/rn.txt'"
ok "Claude: the hook's last line of output as it runs (roadmap 92)" "grep -q 'Running the PreToolUse hook (lint): src/app.c: ok' '$T/rn.txt' && grep -q 'Running the PreToolUse hook (lint): src/net.c: 2 warnings' '$T/rn.txt'"
ok "then the step, with its seconds so far" "grep -Eq 'Running Bash npm run build: [0-9]+ s so far' '$T/rn.txt'"
ok "Codex: a hook while it runs, then the command's last line of output" "grep -q 'Running the preToolUse hook (Checking the command)' '$T/rn.txt' && grep -q 'Running Shell npm run build: compiling module' '$T/rn.txt'"
wait_idle $RC >/dev/null; wait_idle $RX >/dev/null
ok "done: nothing said" "! api /api/threads | grep -q '\"running\"'"
api /api/send "{\"id\":$RC,\"text\":\"build it again\"}" >/dev/null
cat > "$T/rnpage.py" <<PY
from playwright.sync_api import sync_playwright
with sync_playwright() as p:
    b = p.chromium.launch(); pg = b.new_page(viewport={"width": 420, "height": 860})
    pg.goto("http://127.0.0.1:$PORT/?t=$TOK"); pg.wait_for_selector("[data-id='$RC']", timeout=8000); pg.click("[data-id='$RC']")
    seen = []
    for i in range(24):
        pg.wait_for_timeout(500); seen.append(pg.inner_text("#retry"))
    print("RUNNING", " | ".join(x for x in seen if x)); b.close()
PY
python3 "$T/rnpage.py" > "$T/rnpage.txt" 2>&1
ok "the remote page: what's running, under the thread" "grep -q 'Running the PreToolUse hook (lint): src/net.c: 2 warnings' '$T/rnpage.txt' && grep -Eq 'Running Bash npm run build: [0-9]+ s so far' '$T/rnpage.txt' || { tail -3 '$T/rnpage.txt'; false; }"
kill -TERM $SPID; wait $SPID 2>/dev/null
# --- Claude Code's own model list (roadmap 68b): kept from its initialize answer; a Claude thread's models to pick from; the page's Model picker ---
mkdir -p "$T/cm"
export FAKE_STEPS=1 FAKE_MODELS='[{"value":"default","displayName":"Default (recommended)","description":"Opus 5.5 for most work"},{"value":"opus","displayName":"Opus 5.5","description":"Most capable for complex work"},{"value":"fable","displayName":"Fable 5.2","description":"For the hardest problems"}]'; start; unset FAKE_STEPS FAKE_MODELS
CM=$(api /api/new "{\"folder\":\"$T/cm\"}" | num id)
ok "before a session has said: no list (the model's id, as before)" "! api '/api/thread?id=$CM' | grep -q '\"models\"'"
api /api/send "{\"id\":$CM,\"text\":\"hello\"}" >/dev/null; wait_idle $CM >/dev/null
ok "its models, after c3code's default, each with its name and what it's for" "api '/api/thread?id=$CM' | python3 -c \"import json,sys; o=json.load(sys.stdin); sys.exit(0 if [(m['value'], m['name']) for m in o.get('models', [])] == [('', 'Default model'), ('opus', 'Opus 5.5'), ('fable', 'Fable 5.2')] and o['models'][0]['desc'] == 'Opus 5.5 for most work' else 1)\""
ok "kept in the data folder" "grep -q 'Fable 5.2' '$T/data/claude_models.json'"
cat > "$T/modelpage.py" <<PY
from playwright.sync_api import sync_playwright
with sync_playwright() as p:
    b = p.chromium.launch(); pg = b.new_page(viewport={"width": 420, "height": 860})
    pg.goto("http://127.0.0.1:$PORT/?t=$TOK"); pg.wait_for_selector("[data-id='$CM']", timeout=8000); pg.click("[data-id='$CM']")
    pg.wait_for_selector("#modelsel", timeout=8000)
    print("MODELS", " | ".join(pg.locator("#modelsel option").all_inner_texts()))
    pg.select_option("#modelsel", "fable"); pg.wait_for_timeout(1500); b.close()
PY
python3 "$T/modelpage.py" > "$T/modelpage.txt" 2>&1
ok "the remote page: a Model picker with its models" "grep -q 'MODELS Default model | Opus 5.5 | Fable 5.2' '$T/modelpage.txt' || { tail -3 '$T/modelpage.txt'; false; }"
ok "and one chosen there: the thread's model" "api '/api/thread?id=$CM' | grep -q '\"model\":\"fable\"'"
kill -TERM $SPID; wait $SPID 2>/dev/null
# --- a rewind the agent remembers, refused (roadmap 67b): Claude Code's fork up to there, and Codex's cut; each starts afresh, said, with the conversation so far ---
mkdir -p "$T/rr" "$T/rx"
export FAKE_RESUME_REFUSE=1 FAKE_REVERT_FAIL=1; start; unset FAKE_RESUME_REFUSE FAKE_REVERT_FAIL
RR=$(api /api/new "{\"folder\":\"$T/rr\"}" | num id)
RX=$(api /api/new "{\"folder\":\"$T/rx\",\"agent\":\"codex\"}" | num id)
for q in "one" "two"; do api /api/send "{\"id\":$RR,\"text\":\"question $q\"}" >/dev/null; wait_idle $RR >/dev/null; done
for q in "edit the file" "edit the file again"; do api /api/send "{\"id\":$RX,\"text\":\"$q\"}" >/dev/null; wait_idle $RX >/dev/null; done
E=$(api "/api/thread?id=$RR" | python3 -c "import json,sys; print(json.load(sys.stdin)['requests'][1]['entry'])")
NR=$(api /api/rewind "{\"id\":$RR,\"entry\":$E}" | num id)
E=$(api "/api/thread?id=$RX" | python3 -c "import json,sys; print(json.load(sys.stdin)['requests'][1]['entry'])")
NX=$(api /api/rewind "{\"id\":$RX,\"entry\":$E}" | num id)
ok "rewound: said which (its own session, up to there)" "api '/api/thread?id=$NR' | grep -q 'Claude Code goes on from its own session, up to there' && api '/api/thread?id=$NX' | grep -q 'Codex goes on from its own thread, up to there'"
rm -f "$T/rr/fake_claude_msgs.txt"
api /api/send "{\"id\":$NR,\"text\":\"question two, changed\"}" >/dev/null; sleep 4; wait_idle $NR >/dev/null
api /api/send "{\"id\":$NX,\"text\":\"edit the file once more\"}" >/dev/null; sleep 4; wait_idle $NX >/dev/null
ok "refused (Claude Code): said, why, and the message again with the conversation so far" "api '/api/thread?id=$NR' | grep -q 'Claude Code couldn.t go on from its own session up to there (Resume rejected by --resume-drops-turn:' && grep -q 'Earlier in this conversation' '$T/rr/fake_claude_msgs.txt'"
ok "refused (Codex): the fork cut before that turn, refused, said, and afresh" "grep -q 'thread/revert' '$T/rx/fake_codex_log.txt' && api '/api/thread?id=$NX' | grep -q 'Codex couldn.t go on from its own thread up to there (no such turn in this thread)'"
kill -TERM $SPID; wait $SPID 2>/dev/null
# --- Codex takes on Claude Code's setup (roadmap 69b): what it finds, asked; the chosen ones brought over; how it went, in the thread; the page's checklist ---
mkdir -p "$T/su"
start
SU=$(api /api/new "{\"folder\":\"$T/su\",\"agent\":\"codex\"}" | num id)
api /api/send "{\"id\":$SU,\"text\":\"edit the file\"}" >/dev/null; wait_idle $SU >/dev/null
ok "asked: what Codex finds of Claude Code's setup" "api '/api/setup_from_claude?id=$SU' | grep -q '\"asking\":true'"
sleep 1
ok "what it found, each with what it is and where; all chosen but past conversations" "api '/api/setup_from_claude?id=$SU' | python3 -c \"import json,sys; o=json.load(sys.stdin); it=o.get('items',[]); sys.exit(0 if [x['kind'] for x in it]==['AGENTS_MD','SKILLS','MCP_SERVER_CONFIG','SESSIONS'] and [x['chosen'] for x in it]==[True,True,True,False] and it[1]['label'].startswith('Skills (lint, deploy)') else 1)\""
ok "the chosen ones brought over" "api /api/setup_from_claude '{\"id\":'$SU',\"chosen\":[0]}' | grep -q '\"ok\":true'"
sleep 1.5
ok "how it went, in the thread" "api '/api/thread?id=$SU' | grep -q 'Codex brought Claude Code.s setup over: CLAUDE.md, as AGENTS.md (1).'"
ok "only what was chosen" "grep '\"externalAgentConfig/import\"' '$T/su/fake_codex_log.txt' | grep -q AGENTS_MD && ! grep '\"externalAgentConfig/import\"' '$T/su/fake_codex_log.txt' | grep -q SKILLS"
cat > "$T/supage.py" <<PY
from playwright.sync_api import sync_playwright
with sync_playwright() as p:
    b = p.chromium.launch(); pg = b.new_page(viewport={"width": 420, "height": 860})
    pg.goto("http://127.0.0.1:$PORT/?t=$TOK"); pg.wait_for_selector("[data-id='$SU']", timeout=8000); pg.click("[data-id='$SU']")
    pg.wait_for_timeout(1500); pg.click("#setupbtn"); pg.wait_for_selector("#setupgo", timeout=12000)
    print("SETUP", pg.locator("[data-ei]").count(), pg.locator("[data-ei]:checked").count(), pg.inner_text("#setupbox").replace("\n", " | ")); b.close()
PY
python3 "$T/supage.py" > "$T/supage.txt" 2>&1
ok "the remote page: Set Codex up like Claude Code, a checklist" "grep -q 'SETUP 4 3 What Codex found of Claude Code' '$T/supage.txt' || { tail -3 '$T/supage.txt'; false; }"
kill -TERM $SPID; wait $SPID 2>/dev/null
# --- a Codex skill turned off or on (roadmap 70b): its skills, on and off; one turned off, said, and not offered; the page's list ---
mkdir -p "$T/sk"
export FAKE_CODEX_SKILLS=1; start; unset FAKE_CODEX_SKILLS
SK=$(api /api/new "{\"folder\":\"$T/sk\",\"agent\":\"codex\"}" | num id)
api /api/send "{\"id\":$SK,\"text\":\"edit the file\"}" >/dev/null; wait_idle $SK >/dev/null; sleep 0.5
ok "its skills, on and off (all=1)" "api '/api/commands?id=$SK&all=1' | python3 -c \"import json,sys; o=json.load(sys.stdin); sys.exit(0 if [(c['name'], c['on']) for c in o['commands']]==[('pdf-reader', True), ('old-skill', False)] else 1)\""
ok "one turned off" "api /api/skill '{\"id\":'$SK',\"name\":\"pdf-reader\",\"enabled\":false}' | grep -q '\"ok\":true'"
sleep 1
ok "what took effect, said; it isn't offered" "api '/api/thread?id=$SK' | grep -q 'Codex turned the skill pdf-reader off' && ! api '/api/commands?id=$SK' | grep -q pdf-reader"
cat > "$T/skpage.py" <<PY
from playwright.sync_api import sync_playwright
with sync_playwright() as p:
    b = p.chromium.launch(); pg = b.new_page(viewport={"width": 420, "height": 860})
    pg.goto("http://127.0.0.1:$PORT/?t=$TOK"); pg.wait_for_selector("[data-id='$SK']", timeout=8000); pg.click("[data-id='$SK']")
    pg.wait_for_timeout(1500); pg.click("#skillsbtn"); pg.wait_for_selector("#skillsbox", timeout=8000)
    print("SKILLS", pg.inner_text("#skillsbox").replace("\n", " | ")); b.close()
PY
python3 "$T/skpage.py" > "$T/skpage.txt" 2>&1
ok "the remote page: Codex's skills, each on or off, with a button to turn it the other way" "grep -q 'pdf-reader · off Turn on' '$T/skpage.txt' && grep -q 'old-skill · off Turn on' '$T/skpage.txt' || { tail -3 '$T/skpage.txt'; false; }"
kill -TERM $SPID; wait $SPID 2>/dev/null
# --- a rewind's files without git (roadmap 71b): Claude Code's own checkpoints; which would go back, asked (a dry run); put back once asked to; said in the new thread ---
mkdir -p "$T/rf"
start
RF=$(api /api/new "{\"folder\":\"$T/rf\"}" | num id)
for q in "first question" "touch a file"; do api /api/send "{\"id\":$RF,\"text\":\"$q\"}" >/dev/null; wait_idle $RF >/dev/null; done
E=$(api "/api/thread?id=$RF" | python3 -c "import json,sys; print(json.load(sys.stdin)['requests'][1]['entry'])")
ok "rewind files: Claude Code keeps its own checkpoints" "grep -q 'CLAUDE_CODE_ENABLE_SDK_FILE_CHECKPOINTING=1' '$T/rf/fake_env.txt'"
ok "rewind files: no checkpoint of c3code's here, so Claude Code is asked (a dry run)" "api '/api/rewind_files?id=$RF&entry=$E' | grep -q '\"asking\":true'"
sleep 1
ok "rewind files: which would go back, for the question" "api '/api/rewind_files?id=$RF&entry=$E' | python3 -c \"import json,sys; o=json.load(sys.stdin); sys.exit(0 if o.get('can') and o['words'].startswith('This file goes back as it was then (1 added, 0 removed lines undone): touched.txt.') and 'Only the files Claude Code changed itself go back' in o['words'] else 1)\""
NF=$(api /api/rewind "{\"id\":$RF,\"entry\":$E,\"files\":true}" | python3 -c "import json,sys; r=json.load(sys.stdin); print(r['id'] if r.get('files_back') else 'no')")
sleep 1.5
ok "rewind files: put back, and the new thread says which" "[ '$NF' != 'no' ] && [ ! -e '$T/rf/touched.txt' ] && api '/api/thread?id=$NF' | grep -q 'Claude Code put back 1 file as it was then (1 added, 0 removed lines undone): touched.txt' && api '/api/thread?id=$NF' | grep -q 'Claude Code is putting back the files it changed'"
ok "rewind files: asked for that turn's own message, dry first" "[ \"\$(grep '\"dry_run\":true' '$T/rf/fake_claude_rewind.txt' | grep -vc c3-rwf-chg)\" = 1 ] && [ \"\$(grep rewind_files '$T/rf/fake_claude_rewind.txt' | grep -vc c3-rwf-chg)\" = 2 ]"
kill -TERM $SPID; wait $SPID 2>/dev/null
# --- a declined request (roadmap 72b): taken by another model, the reply begun said to be taken back; no other model, said as an error, the request for the message box; the page puts it there ---
mkdir -p "$T/dc"
start
DC=$(api /api/new "{\"folder\":\"$T/dc\"}" | num id)
api /api/send "{\"id\":$DC,\"text\":\"please decline this\"}" >/dev/null; wait_idle $DC >/dev/null
ok "declined, another model took it: the reply begun, said to be taken back" "api '/api/thread?id=$DC' | grep -q 'The reply it began above is taken back: what follows is the new model'"
api /api/send "{\"id\":$DC,\"text\":\"please refuse this\"}" >/dev/null; wait_idle $DC >/dev/null
ok "declined, no other model: said, with why" "api '/api/thread?id=$DC' | grep -q 'The model (claude-opus-5-5) declined your request (cyber): It asked for working malware. Your request is back in the message box'"
ok "the request, for the message box (thread and list)" "api '/api/thread?id=$DC' | python3 -c \"import json,sys; o=json.load(sys.stdin); sys.exit(0 if o.get('declined',{}).get('text')=='please refuse this' else 1)\" && api /api/threads | python3 -c \"import json,sys; sys.exit(0 if any(t.get('declined',{}).get('text')=='please refuse this' for t in json.load(sys.stdin)) else 1)\""
cat > "$T/dcpage.py" <<PY
from playwright.sync_api import sync_playwright
with sync_playwright() as p:
    b = p.chromium.launch(); pg = b.new_page(viewport={"width": 420, "height": 860})
    pg.goto("http://127.0.0.1:$PORT/?t=$TOK"); pg.wait_for_selector("[data-id='$DC']", timeout=8000); pg.click("[data-id='$DC']")
    pg.wait_for_timeout(2000); print("BOX", pg.input_value("#box")); b.close()
PY
python3 "$T/dcpage.py" > "$T/dcpage.txt" 2>&1
ok "the remote page: the declined request back in the message box" "grep -q 'BOX please refuse this' '$T/dcpage.txt' || { tail -3 '$T/dcpage.txt'; false; }"
api /api/send "{\"id\":$DC,\"text\":\"something else\"}" >/dev/null; wait_idle $DC >/dev/null
ok "sent something else: no longer offered" "! api '/api/thread?id=$DC' | grep -q '\"declined\"'"
kill -TERM $SPID; wait $SPID 2>/dev/null
# --- thinking as it goes (roadmap 73b): in what's running now, in the threads' JSON and on the page: Claude Code's about how much so far, Codex's summary heading; gone after ---
mkdir -p "$T/thc" "$T/thx"
start
HC=$(api /api/new "{\"folder\":\"$T/thc\"}" | num id)
HX=$(api /api/new "{\"folder\":\"$T/thx\",\"agent\":\"codex\"}" | num id)
api /api/send "{\"id\":$HX,\"text\":\"edit the file\"}" >/dev/null; wait_idle $HX >/dev/null   # (Codex's thread opened: "edit the file" doesn't ask for approval)
api /api/send "{\"id\":$HC,\"text\":\"think hard about it\"}" >/dev/null
api /api/send "{\"id\":$HX,\"text\":\"think hard about the build\"}" >/dev/null
: > "$T/th.txt"
for i in $(seq 1 16); do api /api/threads >> "$T/th.txt"; echo >> "$T/th.txt"; sleep 0.4; done
ok "thinking: Claude Code's, with about how much so far, as it grows" "[ \$(grep -oE 'Thinking, about [0-9,]+ tokens so far' '$T/th.txt' | sort -u | wc -l) -ge 2 ]"
ok "thinking: Codex's, with its summary's heading" "grep -q 'Thinking: Checking the build script' '$T/th.txt'"
wait_idle $HC >/dev/null; wait_idle $HX >/dev/null
ok "thinking: gone once it's done" "! api /api/threads | grep -q 'Thinking'"
api /api/send "{\"id\":$HX,\"text\":\"think hard about the build again\"}" >/dev/null
cat > "$T/thpage.py" <<PY
from playwright.sync_api import sync_playwright
with sync_playwright() as p:
    b = p.chromium.launch(); pg = b.new_page(viewport={"width": 420, "height": 860})
    pg.goto("http://127.0.0.1:$PORT/?t=$TOK"); pg.wait_for_selector("[data-id='$HX']", timeout=8000); pg.click("[data-id='$HX']")
    seen = []
    for i in range(16):
        pg.wait_for_timeout(400); seen.append(pg.inner_text("#retry"))
    print("THINKING", " | ".join(x for x in seen if x)); b.close()
PY
python3 "$T/thpage.py" > "$T/thpage.txt" 2>&1
ok "the remote page: thinking, under the thread" "grep -q 'Thinking: Checking the build script' '$T/thpage.txt' || { tail -3 '$T/thpage.txt'; false; }"
wait_idle $HX >/dev/null
kill -TERM $SPID; wait $SPID 2>/dev/null
# --- what Codex says while it works (roadmap 74b): an MCP tool's progress; a reply held for a safety check; a faster model said once; on the page ---
mkdir -p "$T/cww"
start
CW=$(api /api/new "{\"folder\":\"$T/cww\",\"agent\":\"codex\"}" | num id)
api /api/send "{\"id\":$CW,\"text\":\"edit the file\"}" >/dev/null; wait_idle $CW >/dev/null   # (Codex's thread opened: "edit the file" doesn't ask for approval)
api /api/send "{\"id\":$CW,\"text\":\"search the issues for the login bug\"}" >/dev/null
: > "$T/cw.txt"
for i in $(seq 1 24); do api /api/threads >> "$T/cw.txt"; echo >> "$T/cw.txt"; sleep 0.4; done
ok "Codex while it works: an MCP tool's progress, with the step" "grep -q 'Running MCP github.search_issues: Fetched 80 of 120 issues' '$T/cw.txt'"
ok "Codex while it works: the reply held for a safety check, with why" "grep -q 'Codex is checking the reply before it shows it (cyber)' '$T/cw.txt'"
wait_idle $CW >/dev/null
ok "Codex while it works: a faster model said once; nothing running after" "[ \"\$(api '/api/thread?id=$CW' | grep -o 'gpt-6.2-sol-mini.s aren.t held this way' | wc -l)\" = 1 ] && ! api /api/threads | grep -q 'checking the reply'"
api /api/send "{\"id\":$CW,\"text\":\"search the issues again\"}" >/dev/null
cat > "$T/cwpage.py" <<PY
from playwright.sync_api import sync_playwright
with sync_playwright() as p:
    b = p.chromium.launch(); pg = b.new_page(viewport={"width": 420, "height": 860})
    pg.goto("http://127.0.0.1:$PORT/?t=$TOK"); pg.wait_for_selector("[data-id='$CW']", timeout=8000); pg.click("[data-id='$CW']")
    seen = []
    for i in range(24):
        pg.wait_for_timeout(400); seen.append(pg.inner_text("#retry"))
    print("WHILE", " | ".join(x for x in seen if x)); b.close()
PY
python3 "$T/cwpage.py" > "$T/cwpage.txt" 2>&1
ok "the remote page: an MCP tool's progress, and the held reply, under the thread" "grep -q 'Fetched [0-9]* of 120 issues' '$T/cwpage.txt' && grep -q 'Codex is checking the reply' '$T/cwpage.txt' || { tail -3 '$T/cwpage.txt'; false; }"
wait_idle $CW >/dev/null
kill -TERM $SPID; wait $SPID 2>/dev/null
# --- Codex reviews the changes (roadmap 75b): its choices; one started as the thread's turn; its review as its reply, under a heading; on the page ---
mkdir -p "$T/crv" && (cd "$T/crv" && git init -q && git -c user.email=t@t -c user.name=t commit -q --allow-empty -m "Add the login route" && echo x > a.txt)
start
CV=$(api /api/new "{\"folder\":\"$T/crv\",\"agent\":\"codex\"}" | num id)
api /api/send "{\"id\":$CV,\"text\":\"edit the file\"}" >/dev/null; wait_idle $CV >/dev/null   # (Codex's thread opened: "edit the file" doesn't ask for approval)
ok "Codex review: what it can review" "api '/api/review?id=$CV' | python3 -c \"import json,sys; o=json.load(sys.stdin); l=[c['label'] for c in o['choices']]; sys.exit(0 if l[0]=='What\\'s not committed' and l[1].startswith('This branch against ') and l[2]=='The last commit: Add the login route' else 1)\""
ok "Codex review: one chosen, started as the thread's turn" "api /api/review '{\"id\":'$CV',\"choice\":0}' | grep -q '\"ok\":true' && grep -q '\"target\":{\"type\":\"uncommittedChanges\"}' '$T/crv/fake_codex_review.txt'"
: > "$T/cv.txt"
for i in $(seq 1 6); do api /api/threads >> "$T/cv.txt"; sleep 0.4; done
ok "Codex review: while it runs, said" "grep -q 'Codex is reviewing what.s not committed\|Running Shell git diff' '$T/cv.txt'"
wait_idle $CV >/dev/null
ok "Codex review: its review, as its reply, under a heading" "api '/api/thread?id=$CV' | grep -q 'Codex.s review of what.s not committed' && api '/api/thread?id=$CV' | grep -q 'the port is read before the config loads'"
CL=$(api /api/new "{\"folder\":\"$T/crv\"}" | num id)
ok "Codex review: not on a Claude thread" "[ \"\$(curl -s -o /dev/null -w '%{http_code}' -H 'Authorization: Bearer $TOK' 'http://127.0.0.1:$PORT/api/review?id=$CL')\" = 400 ]"
cat > "$T/cvpage.py" <<PY
from playwright.sync_api import sync_playwright
with sync_playwright() as p:
    b = p.chromium.launch(); pg = b.new_page(viewport={"width": 420, "height": 860})
    pg.goto("http://127.0.0.1:$PORT/?t=$TOK"); pg.wait_for_selector("[data-id='$CV']", timeout=8000); pg.click("[data-id='$CV']")
    pg.wait_for_timeout(1500); pg.click("#reviewbtn"); pg.wait_for_selector("[data-rv]", timeout=8000)
    print("REVIEW", pg.locator("[data-rv]").count(), pg.inner_text("#reviewbox").replace("\n", " | ")); b.close()
PY
python3 "$T/cvpage.py" > "$T/cvpage.txt" 2>&1
ok "the remote page: Have Codex review the changes, its choices" "grep -q 'REVIEW 3 Have Codex review' '$T/cvpage.txt' || { tail -3 '$T/cvpage.txt'; false; }"
kill -TERM $SPID; wait $SPID 2>/dev/null
# --- a turn's changes without git (roadmap 76b): from the agent, as git's change summary is said, with the files; on the page ---
mkdir -p "$T/ngc" "$T/ngx"
start
NC=$(api /api/new "{\"folder\":\"$T/ngc\"}" | num id)
NX=$(api /api/new "{\"folder\":\"$T/ngx\",\"agent\":\"codex\"}" | num id)
api /api/send "{\"id\":$NC,\"text\":\"touch a file\"}" >/dev/null; wait_idle $NC >/dev/null
api /api/send "{\"id\":$NX,\"text\":\"edit the file\"}" >/dev/null; wait_idle $NX >/dev/null
sleep 1
ok "no git: Claude Code's changes for the turn, from its own dry run" "grep -q '\"request_id\":\"c3-rwf-chg\"' '$T/ngc/fake_claude_rewind.txt' && api '/api/thread?id=$NC' | grep -q '1 file changed, +1 −0 (touched.txt)'"
ok "no git: Codex's, from its turn's diff" "api '/api/thread?id=$NX' | grep -q '1 file changed, +2 −1 (app.js)'"
cat > "$T/ngpage.py" <<PY
from playwright.sync_api import sync_playwright
with sync_playwright() as p:
    b = p.chromium.launch(); pg = b.new_page(viewport={"width": 420, "height": 860})
    pg.goto("http://127.0.0.1:$PORT/?t=$TOK"); pg.wait_for_selector("[data-id='$NX']", timeout=8000); pg.click("[data-id='$NX']")
    pg.wait_for_timeout(1500); print("CONV", pg.inner_text("#conv").replace("\n", " | ")); b.close()
PY
python3 "$T/ngpage.py" > "$T/ngpage.txt" 2>&1
ok "the remote page: the turn's changes, in the conversation" "grep -q '1 file changed, +2 .*1 (app.js)' '$T/ngpage.txt' || { tail -3 '$T/ngpage.txt'; false; }"
kill -TERM $SPID; wait $SPID 2>/dev/null
# --- Codex's own goal (roadmap 77b): given one, Codex works toward it by itself (its own turn: busy); its use while it's active; its status said; cleared; the page's panel ---
mkdir -p "$T/cgl"
start
CG=$(api /api/new "{\"folder\":\"$T/cgl\",\"agent\":\"codex\"}" | num id)
api /api/send "{\"id\":$CG,\"text\":\"edit the file\"}" >/dev/null; wait_idle $CG >/dev/null   # (Codex's thread opened: "edit the file" doesn't ask for approval)
ok "Codex's goal: given, from you, with its budget" "api /api/codex_goal '{\"id\":'$CG',\"objective\":\"List the files here\",\"budget\":100000}' | grep -q '\"ok\":true' && grep -q '\"tokenBudget\":100000' '$T/cgl/fake_codex_goal.txt' && grep -q '\"origin\":\"user\"' '$T/cgl/fake_codex_goal.txt'"
: > "$T/cg.txt"
for i in $(seq 1 8); do api /api/threads >> "$T/cg.txt"; echo >> "$T/cg.txt"; sleep 0.4; done
ok "Codex's goal: it works toward it by itself, busy, its use so far said" "grep -q '\"busy\":true' '$T/cg.txt' && grep -q 'Codex.s goal: [0-9,]* tokens of 100,000' '$T/cg.txt'"
wait_idle $CG >/dev/null
ok "Codex's goal: its status said, and in the thread's JSON" "api '/api/thread?id=$CG' | grep -q 'Codex says its goal is complete: List the files here' && api '/api/thread?id=$CG' | python3 -c \"import json,sys; g=json.load(sys.stdin).get('codex_goal',{}); sys.exit(0 if g.get('status')=='complete' and g.get('budget')==100000 else 1)\""
cat > "$T/cgpage.py" <<PY
from playwright.sync_api import sync_playwright
with sync_playwright() as p:
    b = p.chromium.launch(); pg = b.new_page(viewport={"width": 420, "height": 860})
    pg.goto("http://127.0.0.1:$PORT/?t=$TOK"); pg.wait_for_selector("[data-id='$CG']", timeout=8000); pg.click("[data-id='$CG']")
    pg.wait_for_timeout(1500); pg.click("#goalbtn"); pg.wait_for_selector("#goalbox", timeout=8000)
    print("GOAL", pg.inner_text("#goalbox").replace("\n", " | ")); b.close()
PY
python3 "$T/cgpage.py" > "$T/cgpage.txt" 2>&1
ok "the remote page: Codex's goal, how it stands, and Clear" "grep -q 'GOAL Codex.*s goal' '$T/cgpage.txt' && grep -q 'Codex says its goal is complete' '$T/cgpage.txt' && grep -q 'Clear' '$T/cgpage.txt' || { tail -3 '$T/cgpage.txt'; false; }"
ok "Codex's goal: cleared" "api /api/codex_goal '{\"id\":'$CG',\"action\":\"clear\"}' | grep -q '\"ok\":true' && sleep 1 && api '/api/thread?id=$CG' | grep -q 'Codex.s goal is cleared.' && ! api '/api/thread?id=$CG' | grep -q '\"codex_goal\"'"
kill -TERM $SPID; wait $SPID 2>/dev/null
# --- a project's MCP servers for Codex, whole (roadmap 78): in its thread's config, over stdin (env and headers too); none of them on its command line ---
mkdir -p "$T/cmx" && (cd "$T/cmx" && git init -q) && printf '{"mcpServers":{"docs":{"command":"docs-mcp","args":["--stdio"],"env":{"DOCS_KEY":"k-secret-1"}},"web":{"type":"http","url":"https://mcp.example.com/mcp","headers":{"Authorization":"Bearer t-secret-2"}}}}' > "$T/cmx/.mcp.json"
start
MX=$(api /api/new "{\"folder\":\"$T/cmx\",\"agent\":\"codex\"}" | num id)
api /api/send "{\"id\":$MX,\"text\":\"edit the file\"}" >/dev/null; wait_idle $MX >/dev/null
ok "Codex's MCP servers: in its thread's config, whole (env, and a URL's headers)" "grep 'thread/start' '$T/cmx/fake_codex_log.txt' | grep -q '\"config\":{\"mcp_servers\":{\"docs\":{\"command\":\"docs-mcp\",\"args\":\[\"--stdio\"\],\"env\":{\"DOCS_KEY\":\"k-secret-1\"}},\"web\":{\"url\":\"https://mcp.example.com/mcp\",\"http_headers\":{\"Authorization\":\"Bearer t-secret-2\"}}}}'"
ok "Codex's MCP servers: none of them on its command line" "[ -s '$T/cmx/fake_codex_args.txt' ] && ! grep -q 'mcp_servers\|docs-mcp\|secret' '$T/cmx/fake_codex_args.txt'"
kill -TERM $SPID; wait $SPID 2>/dev/null
# --- when an MCP server asks, under Codex (roadmap 79b): its tool's approval ("for this thread") and its question, here and on the page ---
mkdir -p "$T/cmq" && (cd "$T/cmq" && git init -q)
start
MQ=$(api /api/new "{\"folder\":\"$T/cmq\",\"agent\":\"codex\"}" | num id)
mqlog() { grep "^<< .*\"$1\"" "$T/cmq/fake_codex_log.txt" | tail -1; }
api /api/send "{\"id\":$MQ,\"text\":\"deploy it\"}" >/dev/null; wait_appr $MQ
ok "Codex's MCP tool: an approval here, in words (its server, tool and arguments), always for this thread, listed as needing you" "appr $MQ | python3 -c \"import json,sys; a=json.load(sys.stdin); sys.exit(0 if a['text']==\\\"asker's tool deploy: target web-1\\\" and a['mcp'] and a['always'] and a['always_label']=='Allow for this thread' else 1)\" && api /api/threads | python3 -c \"import json,sys; sys.exit(0 if [t for t in json.load(sys.stdin) if t['id']==$MQ][0]['waiting'] else 1)\" && said $MQ 'Waiting for approval to run an MCP tool: asker.s tool deploy: target web-1'"
cat > "$T/mqpage.py" <<PY
from playwright.sync_api import sync_playwright
with sync_playwright() as p:
    b = p.chromium.launch(); pg = b.new_page(viewport={"width": 420, "height": 860})
    pg.goto("http://127.0.0.1:$PORT/?t=$TOK"); pg.wait_for_selector("[data-id='$MQ']", timeout=8000); pg.click("[data-id='$MQ']")
    pg.wait_for_selector("#appr .appr", timeout=8000)
    print("APPR", pg.inner_text("#appr").replace("\n", " | ")); b.close()
PY
python3 "$T/mqpage.py" > "$T/mqpage.txt" 2>&1
ok "the remote page: Allow this MCP tool?, with Allow for this thread" "grep -q 'APPR Allow this MCP tool?' '$T/mqpage.txt' && grep -q 'Allow for this thread' '$T/mqpage.txt' && ! grep -q 'Always' '$T/mqpage.txt' || { tail -3 '$T/mqpage.txt'; false; }"
ok "for this thread: Codex told to keep it for the session, said" "api /api/approve '{\"id\":$MQ,\"choice\":1}' | grep -q ok && for i in \$(seq 1 40); do [ -n \"\$(mqlog mcp-1)\" ] && break; sleep 0.25; done && mqlog mcp-1 | grep -q '\"action\":\"accept\".*\"persist\":\"session\"' && said $MQ 'Codex won.t ask again for this tool in this thread'"
wait_ask $MQ
ok "then its server's question: here, its form read, listed as needing you" "asked $MQ | python3 -c \"import json,sys; a=json.load(sys.stdin); f=a['fields']; sys.exit(0 if a['server']=='asker' and a['message']=='Which environment?' and [x['name'] for x in f]==['env'] and f[0]['type']=='choice' and a['can_accept'] else 1)\" && said $MQ 'An MCP server asks you (asker): Which environment?'"
ok "answered: Codex gets it, nothing waits; kept for the thread, so no second approval" "api /api/ask/answer '{\"id\":$MQ,\"action\":\"accept\",\"content\":{\"env\":\"prod\"}}' | grep -q ok && wait_idle $MQ && mqlog mcp-2 | grep -q '\"action\":\"accept\",\"content\":{\"env\":\"prod\"}' && said $MQ 'Sent the answer to the MCP server.' && said $MQ 'Deployed both.' && ! grep -q 'mcp-3' '$T/cmq/fake_codex_log.txt' && [ -z \"\$(asked $MQ)\" ] && [ -z \"\$(appr $MQ)\" ]"
api /api/send "{\"id\":$MQ,\"text\":\"deploy it again\"}" >/dev/null; wait_appr $MQ
ok "denied: Codex told, the tool refused, said" "api /api/approve '{\"id\":$MQ,\"choice\":2}' | grep -q ok && wait_idle $MQ && mqlog mcp-1 | grep -q '\"action\":\"decline\"' && said $MQ 'You declined the deploy.' && [ -z \"\$(appr $MQ)\" ]"
kill -TERM $SPID; wait $SPID 2>/dev/null
# --- Codex's Plan mode (roadmap 80b): its questions, its plan to approve, Implement and keep planning, here and on the page ---
mkdir -p "$T/cpl" && (cd "$T/cpl" && git init -q)
start
PL=$(api /api/new "{\"folder\":\"$T/cpl\",\"agent\":\"codex\"}" | num id)
plstarts() { grep '^<< .*"turn/start"' "$T/cpl/fake_codex_log.txt"; }
ok "Codex's modes: plan among them; switched to before its session, from its next message" "api '/api/thread?id=$PL' | python3 -c \"import json,sys; t=json.load(sys.stdin); sys.exit(0 if 'plan' in t['modes'] else 1)\" && api /api/thread/mode '{\"id\":$PL,\"mode\":\"plan\"}' | grep -q ok && api '/api/thread?id=$PL' | grep -q '\"mode\":\"plan\"'"
api /api/send "{\"id\":$PL,\"text\":\"plan the db\"}" >/dev/null; wait_ask $PL
ok "in Plan mode: read-only, its turn says Plan mode; Codex's question here, Codex asks, its form read" "grep '\"thread/start\"' '$T/cpl/fake_codex_log.txt' | grep -q 'read-only' && plstarts | grep -q '\"collaborationMode\":{\"mode\":\"plan\"' && asked $PL | python3 -c \"import json,sys; a=json.load(sys.stdin); f=a['fields']; sys.exit(0 if a['kind']=='codex' and a['message']=='Which database should the app use?' and [x['name'] for x in f]==['q1'] and a['can_accept'] else 1)\" && said $PL 'Codex asks you: Which database should the app use?'"
ok "answered: your answer to Codex by its id; then its plan, to approve, as Codex's, in the thread" "api /api/ask/answer '{\"id\":$PL,\"action\":\"accept\",\"content\":{\"q1\":\"Postgres\"}}' | grep -q ok && said $PL 'Sent your answers to Codex.' && wait_appr $PL && grep -q '\"id\":\"q-1\",\"result\":{\"answers\":{\"db\":{\"answers\":\[\"Postgres\"\]}}}' '$T/cpl/fake_codex_log.txt' && appr $PL | python3 -c \"import json,sys; a=json.load(sys.stdin); sys.exit(0 if a.get('plan') and a.get('codex_plan') and a.get('plan_mode')=='on-request' and not a.get('always') else 1)\" && said $PL 'Codex.s plan, for you to approve' && said $PL 'Use Postgres, as you chose.' || { echo \"    (80b: \$(appr $PL | head -c 400))\"; grep -c 'q-1' '$T/cpl/fake_codex_log.txt'; false; }"
cat > "$T/plpage.py" <<PY
from playwright.sync_api import sync_playwright
with sync_playwright() as p:
    b = p.chromium.launch(); pg = b.new_page(viewport={"width": 420, "height": 860})
    pg.goto("http://127.0.0.1:$PORT/?t=$TOK"); pg.wait_for_selector("[data-id='$PL']", timeout=8000); pg.click("[data-id='$PL']")
    pg.wait_for_selector("#planbox", timeout=8000)
    print("PLAN", pg.inner_text("#appr").replace("\n", " | ")); b.close()
PY
python3 "$T/plpage.py" > "$T/plpage.txt" 2>&1
ok "the remote page: Codex's plan, Implement (back to its mode) or keep planning" "grep -q 'PLAN Codex.*s plan, for you to approve' '$T/plpage.txt' && grep -q 'Implement, back to on-request mode' '$T/plpage.txt' && grep -q 'Keep planning' '$T/plpage.txt' && ! grep -q 'Approve' '$T/plpage.txt' || { tail -3 '$T/plpage.txt'; false; }"
api /api/approve "{\"id\":$PL,\"choice\":2,\"message\":\"add a cache too, then plan the db again\"}" >/dev/null; wait_ask $PL
ok "keep planning: your words go, still in Plan mode" "said $PL 'Kept planning: your words go to Codex.' && plstarts | tail -1 | grep -q 'add a cache too' && plstarts | tail -1 | grep -q '\"collaborationMode\":{\"mode\":\"plan\"' && api '/api/thread?id=$PL' | grep -q '\"mode\":\"plan\"'"
api /api/ask/answer "{\"id\":$PL,\"action\":\"accept\",\"content\":{\"q1\":\"SQLite (Recommended)\"}}" >/dev/null; wait_appr $PL
ok "Implement: back to on-request, Implement the plan. in Default mode with its sandbox" "api /api/approve '{\"id\":$PL,\"choice\":0}' | grep -q ok && wait_idle $PL && said $PL 'Implementing the plan: back to on-request mode.' && said $PL 'Implemented, in Default mode (sandbox workspaceWrite).' && api '/api/thread?id=$PL' | grep -q '\"mode\":\"on-request\"' && [ -z \"\$(appr $PL)\" ]"
api /api/send "{\"id\":$PL,\"text\":\"search the web\"}" >/dev/null; sleep 1; wait_idle $PL
ok "Codex's web searches and the image it viewed, as steps named as Claude's are (roadmap 81)" "said $PL 'WebSearch.. .sqlite wal mode' && said $PL 'WebFetch.. .https://sqlite.org/wal.html' && said $PL \"WebFetch.. .'checkpoint' in https://sqlite.org/wal.html\" && said $PL 'ViewImage.. .C:' && said $PL 'shot.png' && said $PL 'WAL mode it is' || { api '/api/thread?id=$PL' | grep -o 'search the web.*' | head -c 600; false; }"
api /api/send "{\"id\":$PL,\"text\":\"ask a subagent\"}" >/dev/null; sleep 1
ok "Codex's subagent, while it runs: one of the thread's tasks, by its task name (roadmap 93)" "api '/api/thread?id=$PL' | python3 -c \"import json,sys; t=json.load(sys.stdin)['tasks']; sys.exit(0 if any(x['id']=='th_sub1' and x['description']=='check_style' and x.get('kind')=='Codex subagent' for x in t) else 1)\""
wait_idle $PL
ok "its end said once, with its last words; its own reply, steps and turn's end aren't the thread's" "[ \$(api '/api/thread?id=$PL' | grep -o 'Style is clean' | wc -l) = 1 ] && said $PL 'A subagent finished: check_style. Style is clean: no lint errors in src.' && said $PL 'The subagent checked the style.' && ! said $PL 'npx eslint' || { api '/api/thread?id=$PL' | grep -o 'ask a subagent.*' | head -c 700; false; }"
api /api/send "{\"id\":$PL,\"text\":\"start a slow subagent\"}" >/dev/null; sleep 1; wait_idle $PL
ok "one that outlives the turn: still listed, and counted in the list of threads" "api '/api/thread?id=$PL' | grep -q '\"id\":\"th_sub2\"' && api /api/threads | python3 -c \"import json,sys; d=json.load(sys.stdin); t=d if isinstance(d,list) else d.get('threads',[]); sys.exit(0 if any(x['id']==$PL and x.get('background')==1 for x in t) else 1)\" && ! said $PL 'Still soaking'"
cat > "$T/subpage.py" <<PY
from playwright.sync_api import sync_playwright
with sync_playwright() as p:
    b = p.chromium.launch(); pg = b.new_page(viewport={"width": 420, "height": 860})
    pg.goto("http://127.0.0.1:$PORT/?t=$TOK"); pg.wait_for_selector("[data-id='$PL']", timeout=8000); pg.click("[data-id='$PL']"); pg.wait_for_selector("[data-task=th_sub2]", timeout=8000)
    print("LABEL", pg.get_attribute("[data-task=th_sub2]", "aria-label")); print("OUTPUT", pg.query_selector("[data-tout=th_sub2]") is not None)
    pg.click("[data-task=th_sub2]"); pg.wait_for_timeout(2500); b.close()
PY
python3 "$T/subpage.py" > "$T/subpage.txt" 2>&1
for i in $(seq 1 40); do said $PL 'A subagent was stopped' && break; sleep 0.25; done
ok "the remote page: Stop beside it, named as a subagent (no output to show); it stops it alone, through turn/interrupt for its thread" "grep -q 'LABEL Stop this subagent: soak_test' '$T/subpage.txt' && grep -q 'OUTPUT False' '$T/subpage.txt' && grep -q '\"threadId\":\"th_sub2\",\"turnId\":\"tsub_2\"' '$T/cpl/fake_codex_substop.txt' && said $PL 'A subagent was stopped: soak_test.' && ! api '/api/thread?id=$PL' | grep -q '\"id\":\"th_sub2\"' || { cat '$T/subpage.txt' | tail -3; false; }"
# --- Codex's commands that outlive the turn (roadmap 98): one still running at its turn's end is one of the thread's tasks; its end said with its exit code and output; Stop on the page sends thread/backgroundTerminals/terminate ---
api /api/send "{\"id\":$PL,\"text\":\"start a quick server\"}" >/dev/null; sleep 1; wait_idle $PL
ok "Codex's command still running at its turn's end: one of the thread's tasks (roadmap 98)" "api '/api/thread?id=$PL' | python3 -c \"import json,sys; t=json.load(sys.stdin)['tasks']; sys.exit(0 if any(x['id']=='codex-cmd-4343' and x['description']=='npm run serve -- --once' and x.get('kind')=='Codex command' for x in t) else 1)\" && said $PL 'The server is running.'"
for i in $(seq 1 40); do said $PL 'A background command finished' && break; sleep 0.25; done
ok "its end said once, with its exit code and how its output ends; its output after the turn isn't a step" "said $PL 'A background command finished: npm run serve -- --once. Exit code 0. Its output ends: listening on 5173 served 1 request.' && api '/api/thread?id=$PL' | python3 -c \"import json,sys; sys.exit(0 if json.load(sys.stdin)['markdown'].count('listening on 5173') == 1 else 1)\""
api /api/send "{\"id\":$PL,\"text\":\"start the dev server\"}" >/dev/null; sleep 1; wait_idle $PL
cat > "$T/cmdpage.py" <<PY
from playwright.sync_api import sync_playwright
with sync_playwright() as p:
    b = p.chromium.launch(); pg = b.new_page(viewport={"width": 420, "height": 860})
    pg.goto("http://127.0.0.1:$PORT/?t=$TOK"); pg.wait_for_selector("[data-id='$PL']", timeout=8000); pg.click("[data-id='$PL']"); pg.wait_for_selector("[data-task=codex-cmd-4242]", timeout=8000)
    print("LABEL", pg.get_attribute("[data-task=codex-cmd-4242]", "aria-label")); print("OUTPUT", pg.query_selector("[data-tout=codex-cmd-4242]") is not None)
    pg.click("[data-task=codex-cmd-4242]"); pg.wait_for_timeout(2500); b.close()
PY
python3 "$T/cmdpage.py" > "$T/cmdpage.txt" 2>&1
for i in $(seq 1 40); do said $PL 'A background command was stopped' && break; sleep 0.25; done
ok "the remote page: Stop beside it, named as a background command (no output to show); thread/backgroundTerminals/terminate with its processId; said" "grep -q 'LABEL Stop this background command: npm run dev' '$T/cmdpage.txt' && grep -q 'OUTPUT False' '$T/cmdpage.txt' && grep -q '\"processId\":\"4242\"' '$T/cpl/fake_codex_bgstop.txt' && said $PL 'A background command was stopped: npm run dev.' && ! api '/api/thread?id=$PL' | grep -q '\"id\":\"codex-cmd-4242\"' || { cat '$T/cmdpage.txt' | tail -3; false; }"
# --- What an organization allows Codex (roadmap 99): a thread in "never" mode where the requirements allow only asking and the read-only and folder sandboxes ---
mkdir -p "$T/creq" && (cd "$T/creq" && git init -q && touch fake_codex_reqs.on)
RQ=$(api /api/new "{\"folder\":\"$T/creq\",\"agent\":\"codex\"}" | num id)
api /api/thread/mode "{\"id\":$RQ,\"mode\":\"never\"}" >/dev/null
api /api/send "{\"id\":$RQ,\"text\":\"edit the file\"}" >/dev/null; sleep 1; wait_idle $RQ
ok "Codex fell back from what its organization doesn't allow: said once, in plain words, not Codex's (roadmap 99)" "grep -q '\"id\":2000000099,\"method\":\"configRequirements/read\"' '$T/creq/fake_codex_log.txt' && api '/api/thread?id=$RQ' | python3 -c \"import json,sys; m=json.load(sys.stdin)['markdown']; sys.exit(0 if m.count('don\\'t allow full access or working without asking: Codex works read-only, asking when it needs to.') == 1 and 'disallowed by requirements' not in m and 'Managed {' not in m else 1)\""
api /api/thread/mode "{\"id\":$RQ,\"mode\":\"on-request\"}" >/dev/null; api /api/thread/mode "{\"id\":$RQ,\"mode\":\"never\"}" >/dev/null
api /api/send "{\"id\":$RQ,\"text\":\"and now\"}" >/dev/null; sleep 1; wait_idle $RQ
ok "a mode switched in place: what isn't allowed not sent, said what Codex goes on with; the next message went" "said $RQ 'Codex goes on writing only in its folder, asking when it needs to.' && [ \$(grep -c . '$T/creq/fake_codex_reqs.txt') -eq 2 ] && tail -1 '$T/creq/fake_codex_reqs.txt' | grep -q '\"workspaceWrite\"' && ! tail -1 '$T/creq/fake_codex_reqs.txt' | grep -q 'dangerFullAccess' && said $RQ 'Second turn works too.'"
mkdir -p "$T/ctools" && (cd "$T/ctools" && git init -q)
CTL=$(api /api/new "{\"folder\":\"$T/ctools\"}" | num id)
api /api/send "{\"id\":$CTL,\"text\":\"use the tools\"}" >/dev/null; sleep 1; wait_idle $CTL
ok "Claude's steps said by what they do: a skill, a wake-up, a schedule, a message, a notebook, a worktree (roadmap 82)" "said $CTL 'Skill.. .pdf' && said $CTL 'ScheduleWakeup.. .in 20 min: watching CI' && said $CTL 'CronCreate.. .0 9 \\* \\* 1-5 check the build' && said $CTL 'SendMessage.. .to researcher' && said $CTL 'NotebookEdit.. .analysis.ipynb' && said $CTL 'ExitWorktree.. .keep it' || { api '/api/thread?id=$CTL' | grep -o 'use the tools.*' | head -c 700; false; }"
# --- a thread's other repositories (roadmap 101): attached and removed here; Claude Code gets --add-dir, Codex its thread's writable roots and skills' folders, another agent is told in the first message; only who may manage it changes them ---
rm -rf "$T/xr" "$T/xr-api" "$T/xr-web"; mkdir -p "$T/xr" "$T/xr-api" "$T/xr-web" && (cd "$T/xr" && git init -q)
XR=$(api /api/new "{\"folder\":\"$T/xr\"}" | num id)
api /api/send "{\"id\":$XR,\"text\":\"hello\"}" >/dev/null; sleep 1; wait_idle $XR >/dev/null
rm -f "$T/xr/fake_claude_args.txt"
ok "attached while Claude Code runs: said, it picks it up with the next message" "api /api/thread/repos '{\"id\":$XR,\"add\":\"$T/xr-api\"}' | grep -q true && said $XR 'This thread also works in $T/xr-api (Claude picks it up with your next message).'"
ok "listed with the thread, and how many in the list" "api '/api/thread?id=$XR' | python3 -c \"import json,sys; sys.exit(0 if json.load(sys.stdin)['repos']==['$T/xr-api'] else 1)\" && api /api/threads | python3 -c \"import json,sys; sys.exit(0 if [t for t in json.load(sys.stdin) if t['id']==$XR][0]['repos']==1 else 1)\""
api /api/send "{\"id\":$XR,\"text\":\"and the api\"}" >/dev/null; sleep 1; wait_idle $XR >/dev/null
ok "Claude Code started again, resumed, with --add-dir" "grep -q -- '--resume' '$T/xr/fake_claude_args.txt' && grep -q -- '--add-dir \"$T/xr-api\"\|--add-dir $T/xr-api' '$T/xr/fake_claude_args.txt'"
ok "refused, said why: the thread's own folder, one already there, one that isn't on this computer, neither or both" "api /api/thread/repos '{\"id\":$XR,\"add\":\"$T/xr\"}' | grep -q 'own folder' && api /api/thread/repos '{\"id\":$XR,\"add\":\"$T/xr-api\"}' | grep -q 'already' && api /api/thread/repos '{\"id\":$XR,\"add\":\"$T/nowhere-xr\"}' | grep -q 'exist on this computer' && api /api/thread/repos '{\"id\":$XR}' | grep -q 'Which' && api /api/thread/repos '{\"id\":$XR,\"remove\":\"$T/xr-web\"}' | grep -q 'work in'"
CYT=$(api /api/people/add '{"name":"Cy"}' | python3 -c "import json,sys; print(json.load(sys.stdin)['token'])")
api /api/share "{\"id\":$XR,\"level\":\"control\"}" >/dev/null
ok "a teammate with control may send, not change them (they widen what the agent can write)" "as $CYT /api/thread/repos '{\"id\":$XR,\"add\":\"$T/xr-web\"}' | grep -qv true && ! api '/api/thread?id=$XR' | grep -q 'xr-web'"
api /api/share "{\"id\":$XR,\"level\":\"private\"}" >/dev/null
ok "removed: said" "api /api/thread/repos '{\"id\":$XR,\"remove\":\"$T/xr-api\"}' | grep -q true && said $XR 'This thread no longer works in $T/xr-api.' && api '/api/thread?id=$XR' | grep -q '\"repos\":\[\]'"
XC=$(api /api/new "{\"folder\":\"$T/xr\",\"agent\":\"codex\"}" | num id)
rm -f "$T/xr/fake_codex_log.txt"
api /api/thread/repos "{\"id\":$XC,\"add\":\"$T/xr-web\"}" >/dev/null
api /api/send "{\"id\":$XC,\"text\":\"edit both\"}" >/dev/null; sleep 1; wait_idle $XC >/dev/null
ok "Codex: its thread's writable roots and its skills' folders" "grep 'thread/start' '$T/xr/fake_codex_log.txt' | grep -q '\"writable_roots\":\[\"$T/xr-web\"\]' && grep 'skills/list' '$T/xr/fake_codex_log.txt' | grep -q '\"cwds\":\[\"$T/xr\",\"$T/xr-web\"\]'"
XG=$(api /api/new "{\"folder\":\"$T/xr\",\"agent\":\"grok\"}" | num id)
rm -f "$T/xr/fake_acp_log.txt"
api /api/thread/repos "{\"id\":$XG,\"add\":\"$T/xr-web\"}" >/dev/null
ok "another agent: said without a restart" "said $XG 'This thread also works in $T/xr-web.' && ! said $XG 'picks it up'"
api /api/send "{\"id\":$XG,\"text\":\"first one\"}" >/dev/null; sleep 1; wait_idle $XG >/dev/null; sleep 1
api /api/send "{\"id\":$XG,\"text\":\"second one\"}" >/dev/null; sleep 1; wait_idle $XG >/dev/null; sleep 1
ok "...told them with its first message, once" "[ \$(grep -c 'This task also involves these other repositories' '$T/xr/fake_acp_log.txt') = 1 ] && grep 'first one' '$T/xr/fake_acp_log.txt' | grep -q 'This task also involves' && grep -q -- '- $T/xr-web' '$T/xr/fake_acp_log.txt'"
cat > "$T/xrpage.py" <<PY
from playwright.sync_api import sync_playwright
with sync_playwright() as p:
    b = p.chromium.launch(); pg = b.new_page(viewport={"width": 420, "height": 860})
    pg.goto("http://127.0.0.1:$PORT/?t=$TOK"); pg.wait_for_selector("[data-id='$XR']", timeout=8000); pg.click("[data-id='$XR']"); pg.wait_for_selector("#repoaddb", timeout=8000)
    pg.fill("#repoadd", "$T/xr-web"); pg.click("#repoaddb"); pg.wait_for_selector("#reporm0", timeout=8000); pg.wait_for_timeout(1500)
    print("BOX", pg.inner_text("#reposbox").replace("\n", " | ")); print("RM", pg.get_attribute("#reporm0", "aria-label")); print("CONV", pg.inner_text("#conv").replace("\n", " | ")); b.close()
PY
python3 "$T/xrpage.py" > "$T/xrpage.txt" 2>&1
ok "the remote page: attached there, listed with Remove, named; said in the thread" "grep -q 'BOX Also works in:.*$T/xr-web' '$T/xrpage.txt' && grep -q 'RM Stop working in $T/xr-web' '$T/xrpage.txt' && grep -q 'This thread also works in $T/xr-web' '$T/xrpage.txt'"
kill -TERM $SPID; wait $SPID 2>/dev/null
start
ok "after a restart: kept" "api '/api/thread?id=$XR' | grep -q '\"repos\":\[\"$T/xr-web\"\]'"
# --- Codex thinking on a local model (roadmap 102): its reasoning as text, no summary: "Thinking" while it comes, no heading; gone when it's done ---
mkdir -p "$T/lthink" && (cd "$T/lthink" && git init -q)
LK=$(api /api/new "{\"folder\":\"$T/lthink\",\"agent\":\"codex\"}" | num id)
api /api/send "{\"id\":$LK,\"text\":\"think locally about it\"}" >/dev/null
seen=""; for i in $(seq 1 30); do r=$(api "/api/thread?id=$LK" | python3 -c "import json,sys; print(json.load(sys.stdin).get('running',''))"); seen="$seen|$r"; sleep 0.25; done
wait_idle $LK >/dev/null
ok "Codex thinking on a local model: said while its reasoning comes as text, with no heading; gone once it's done (roadmap 102)" "echo '$seen' | grep -q '|Thinking|' && ! echo '$seen' | grep -q 'Thinking:' && [ -z \"\$(api '/api/thread?id=$LK' | python3 -c \"import json,sys; print(json.load(sys.stdin).get('running',''))\")\" ]"
# --- the agent's reasoning (roadmap 103): kept in the thread, in its markdown only when asked; each agent's; the page's Show reasoning, remembered in that browser ---
mkdir -p "$T/rsn" && (cd "$T/rsn" && git init -q)
RC=$(api /api/new "{\"folder\":\"$T/rsn\"}" | num id)
api /api/send "{\"id\":$RC,\"text\":\"hello\"}" >/dev/null; sleep 1; wait_idle $RC >/dev/null
md() { api "/api/thread?id=$1${2:-}" | python3 -c "import json,sys; print(json.load(sys.stdin)['markdown'])"; }
ok "Claude Code's thinking: kept, shown only when asked, as a quote" "! md $RC | grep -q 'Thinking:' && md $RC '&reasoning=1' | grep -q '^> \*\*Thinking:\*\* The user wants turn'"
RX=$(api /api/new "{\"folder\":\"$T/rsn\",\"agent\":\"codex\"}" | num id)
api /api/send "{\"id\":$RX,\"text\":\"think hard about the build\"}" >/dev/null; sleep 1; wait_idle $RX >/dev/null
ok "Codex's reasoning summary: kept, shown when asked" "md $RX '&reasoning=1' | grep -q 'Thinking:.*Checking the build script' && ! md $RX | grep -q 'Checking the build script'"
RG=$(api /api/new "{\"folder\":\"$T/rsn\",\"agent\":\"grok\"}" | num id)
api /api/send "{\"id\":$RG,\"text\":\"look around\"}" >/dev/null; sleep 1; wait_idle $RG >/dev/null; sleep 1
ok "an ACP agent's thought: kept, shown when asked" "md $RG '&reasoning=1' | grep -q 'Thinking:.*Looking at the project structure first.'"
cat > "$T/rsnpage.py" <<PY
from playwright.sync_api import sync_playwright
with sync_playwright() as p:
    b = p.chromium.launch(); pg = b.new_page(viewport={"width": 420, "height": 860})
    pg.goto("http://127.0.0.1:$PORT/?t=$TOK"); pg.wait_for_selector("[data-id='$RC']", timeout=8000); pg.click("[data-id='$RC']"); pg.wait_for_selector("#reasonbtn", timeout=8000); pg.wait_for_timeout(1500)
    print("BEFORE", "Thinking:" in pg.inner_text("#conv"), pg.get_attribute("#reasonbtn", "aria-pressed"))
    pg.click("#reasonbtn"); pg.wait_for_timeout(2000)
    print("AFTER", "Thinking:" in pg.inner_text("#conv"), pg.get_attribute("#reasonbtn", "aria-pressed"), pg.inner_text("#reasonbtn"))
    pg.reload(); pg.wait_for_selector("[data-id='$RC']", timeout=8000); pg.click("[data-id='$RC']"); pg.wait_for_timeout(2500)
    print("KEPT", "Thinking:" in pg.inner_text("#conv"), pg.get_attribute("#reasonbtn", "aria-pressed")); b.close()
PY
python3 "$T/rsnpage.py" > "$T/rsnpage.txt" 2>&1
ok "the remote page: Show reasoning shows it; remembered in that browser" "grep -q 'BEFORE False false' '$T/rsnpage.txt' && grep -q 'AFTER True true Hide reasoning' '$T/rsnpage.txt' && grep -q 'KEPT True true' '$T/rsnpage.txt'"
# --- your saved prompts (roadmap 104): <data>/prompts.md, the starter set on first use; listed first after "/", filled for the thread; the page puts one's text in the box ---
ok "saved prompts: the starter set, written on first use, listed first" "api '/api/commands?id=$RC' | python3 -c \"import json,sys; c=json.load(sys.stdin)['commands']; s=[x['name'] for x in c if x.get('saved')]; sys.exit(0 if s==['review','tests','explain','commit','plan'] and c[0].get('saved') else 1)\" && grep -q '^## review' '$T/data/prompts.md'"
mkdir -p "$T/spr" && (cd "$T/spr" && git init -q && git commit -q --allow-empty -m init && git checkout -q -b feature-x)
SPT=$(api /api/new "{\"folder\":\"$T/spr\"}" | num id)
printf '# mine\n\n## fixit\nFix this: {{last_error}}\nOn {{branch}} in {{folder}}, {{clipboard}}.\n' > "$T/data/prompts.md"
ok "a changed prompts.md: read again; its placeholders filled for the thread, {{clipboard}} as written" "api '/api/commands?id=$SPT' | python3 -c \"import json,sys; c=[x for x in json.load(sys.stdin)['commands'] if x.get('saved')]; sys.exit(0 if len(c)==1 and c[0]['name']=='fixit' and c[0]['description']=='Fix this: {{last_error}}' and c[0]['prompt']=='Fix this: (no recent error in this thread)\nOn feature-x in $T/spr, {{clipboard}}.' else 1)\""
cat > "$T/sppage.py" <<PY
from playwright.sync_api import sync_playwright
with sync_playwright() as p:
    b = p.chromium.launch(); pg = b.new_page(viewport={"width": 420, "height": 900})
    pg.goto("http://127.0.0.1:$PORT/?t=$TOK"); pg.wait_for_selector(".t >> nth=0", timeout=8000)
    pg.evaluate("open_($SPT)"); pg.wait_for_selector("#box", state="visible", timeout=4000)
    pg.fill("#box", ""); pg.type("#box", "/fix")
    pg.wait_for_selector("#cmds button", timeout=4000)
    print("PAGE", pg.inner_text("#cmds").replace("\n", " | "))
    pg.click("#cmds button:has-text('/fixit')")
    print("BOX", pg.input_value("#box").replace("\n", " | "))
    b.close()
PY
python3 "$T/sppage.py" > "$T/sppage.txt" 2>&1
ok "the remote page: after \"/\", your saved prompt, said as yours; picked, its text in the box" "grep -qF 'PAGE /fixit | Your saved prompt: Fix this: {{last_error}}' '$T/sppage.txt' && grep -qF 'BOX Fix this: (no recent error in this thread) | On feature-x in $T/spr, {{clipboard}}.' '$T/sppage.txt'"
rm -f "$T/data/prompts.md"
# --- a branch's CI checks (roadmap 105): gh pr checks, said in the thread; a failure's logs to the agent; no gh, said ---
mkdir -p "$T/bin"; export PATH="$T/bin:$PATH"   # (a fresh $T since the first: its own stand-in gh)
[ -f "$T/bin/gh" ] && cp "$T/bin/gh" "$T/gh.keep"
cat > "$T/bin/gh" <<'GH'
#!/bin/sh
# a stand-in GitHub CLI for CI: "pr checks" (FAKE_CI in the folder: fail or pass), "run view N --log-failed"
case "$1 $2" in
  "pr checks") if [ -f fake_ci_fail ]; then
      echo '[{"name":"lint","state":"SUCCESS","bucket":"pass","link":"https://github.com/me/app/actions/runs/700/job/1"},{"name":"build","state":"FAILURE","bucket":"fail","link":"https://github.com/me/app/actions/runs/701/job/2"}]'; exit 1
    else echo '[{"name":"lint","state":"SUCCESS","bucket":"pass","link":"x"},{"name":"build","state":"SUCCESS","bucket":"pass","link":"y"}]'; fi ;;
  "run view") echo "build	Run npm test	src/app.test.js: expected 3000, got NaN"; echo "build	Run npm test	1 failing" ;;
  *) echo "https://github.com/o/r/pull/7" ;;
esac
GH
chmod +x "$T/bin/gh"
mkdir -p "$T/ci" && (cd "$T/ci" && git init -q)
CI=$(api /api/new "{\"folder\":\"$T/ci\"}" | num id)
ci_said() { for i in $(seq 1 40); do said $1 "$2" && return 0; sleep 0.25; done; return 1; }
api /api/ci "{\"id\":$CI}" >/dev/null
ok "CI, all passing: said in the thread, nothing to hand over" "ci_said $CI 'CI: all 2 checks passed' && ! api '/api/thread?id=$CI' | grep -q '\"ci_fix\"' && api /api/ci/fix '{\"id\":$CI}' | grep -q 'check CI first'"
touch "$T/ci/fake_ci_fail"
api /api/ci "{\"id\":$CI}" >/dev/null
ok "CI, one failing: said, as the desktop says it; the failure kept to hand over" "ci_said $CI 'CI: 1 failing (build), 1 passed, 0 pending' && api '/api/thread?id=$CI' | grep -q '\"ci_fix\":true'"
rm -f "$T/ci/fake_claude_msgs.txt"
api /api/ci/fix "{\"id\":$CI}" >/dev/null; sleep 1; wait_idle $CI >/dev/null
ok "...handed to the agent: what failed and the end of the failed run's log" "said $CI 'The CI checks on this branch.s pull request are failing: build.' && said $CI 'The end of the failed log (run 701)' && said $CI 'expected 3000, got NaN' && ! api '/api/thread?id=$CI' | grep -q '\"ci_fix\"'"
CYC=$(api /api/people/add '{"name":"Cyd"}' | python3 -c "import json,sys; print(json.load(sys.stdin)['token'])")
api /api/share "{\"id\":$CI,\"level\":\"watch\"}" >/dev/null
ok "a teammate who may only watch can't ask" "! as $CYC /api/ci '{\"id\":$CI}' | grep -q true"
api /api/share "{\"id\":$CI,\"level\":\"private\"}" >/dev/null
cat > "$T/cipage.py" <<PY
from playwright.sync_api import sync_playwright
with sync_playwright() as p:
    b = p.chromium.launch(); pg = b.new_page(viewport={"width": 420, "height": 860})
    pg.goto("http://127.0.0.1:$PORT/?t=$TOK"); pg.wait_for_selector("[data-id='$CI']", timeout=8000); pg.click("[data-id='$CI']"); pg.wait_for_selector("#cibtn", timeout=8000)
    pg.click("#cibtn"); pg.wait_for_selector("#cifix", timeout=10000)
    print("FIX", pg.inner_text("#cifix")); print("CONV", pg.inner_text("#conv").replace("\n", " | ")); b.close()
PY
python3 "$T/cipage.py" > "$T/cipage.txt" 2>&1
ok "the remote page: Check CI; after a failure, Ask the agent to fix the failing checks" "grep -q 'FIX Ask the agent to fix the failing checks' '$T/cipage.txt' && grep -q 'CI: 1 failing (build)' '$T/cipage.txt'"
printf '#!/bin/sh\nexit 4\n' > "$T/bin/gh"   # (gh signed out: it says nothing)
api /api/ci "{\"id\":$CI}" >/dev/null
ok "gh signed out: said" "ci_said $CI 'CI: gh isn.t installed or isn.t signed in'"
if [ -f "$T/gh.keep" ]; then cp "$T/gh.keep" "$T/bin/gh"; else rm -f "$T/bin/gh"; fi
# --- what Auto mode couldn't check (roadmap 106): Claude Code 2.1.337's result, said plainly; not a failed turn ---
mkdir -p "$T/unch" && (cd "$T/unch" && git init -q)
UN=$(api /api/new "{\"folder\":\"$T/unch\"}" | num id)
api /api/send "{\"id\":$UN,\"text\":\"run the tests, unchecked\"}" >/dev/null; sleep 1; wait_idle $UN >/dev/null
ok "what Auto mode couldn't check: which steps, what to do; the reply; not a failed turn, nor Claude Code's tag" "said $UN 'Auto mode couldn.t check some of Claude Code.s steps, so they didn.t run: Bash (2 calls), Write. They weren.t judged unsafe. Auto mode.s check doesn.t run in this session: to run them, switch this thread to another mode.' && said $UN 'I tried to run the tests but couldn' && ! said $UN 'The turn failed' && ! said $UN 'auto_mode_unchecked'"
# --- other people's pull requests (roadmap 107): listed through gh; one's description and review comments; a thread on its branch to check it out, review it, or address them ---
mkdir -p "$T/bin"; export PATH="$T/bin:$PATH"
[ -f "$T/bin/gh" ] && cp "$T/bin/gh" "$T/gh.keep2"
cat > "$T/bin/gh" <<'GH'
#!/bin/sh
# a stand-in GitHub CLI for pull requests
case "$1 $2" in
  "pr list") echo '[{"number":12,"title":"Fix the port","author":{"login":"ana"},"headRefName":"fix-port","isDraft":false,"reviewDecision":"CHANGES_REQUESTED","url":"u"},{"number":13,"title":"Docs","author":{"login":"bo"},"headRefName":"docs","isDraft":true,"reviewDecision":""}]' ;;
  "pr view") echo '{"number":12,"title":"Fix the port","body":"It reads PORT.","url":"u","comments":[],"reviews":[{"author":{"login":"bo"},"state":"CHANGES_REQUESTED","body":"Add a test."}]}' ;;
  "api repos/{owner}/{repo}/pulls/12/comments") echo '[{"path":"src/app.js","line":2,"user":{"login":"bo"},"body":"Use 8080 here."}]' ;;
  "pr checkout") git checkout -q -b "pr-$3" 2>/dev/null; echo "Switched to branch 'fix-port'" ;;
  *) echo "https://github.com/o/r/pull/7" ;;
esac
GH
chmod +x "$T/bin/gh"
rm -rf "$T/prr" && mkdir -p "$T/prr" && (cd "$T/prr" && git init -q && git commit -q --allow-empty -m init)
PR=$(api /api/new "{\"folder\":\"$T/prr\"}" | num id)
prs() { for i in $(seq 1 40); do o=$(api "/api/prs?id=$PR${1:-}"); echo "$o" | grep -q '"prs"' && { echo "$o"; return; }; sleep 0.25; done; echo "$o"; }
ok "the open pull requests, through gh: number, title, author, branch, draft, the review in words" "prs | python3 -c \"import json,sys; p=json.load(sys.stdin)['prs']; sys.exit(0 if p[0]=={'number':12,'title':'Fix the port','author':'ana','branch':'fix-port','review':'changes requested'} and p[1]['draft'] and p[1]['review']=='' else 1)\""
prv() { for i in $(seq 1 40); do o=$(api "/api/prs/view?id=$PR&number=12"); echo "$o" | grep -q '"title"' && { echo "$o"; return; }; sleep 0.25; done; echo "$o"; }
ok "one's description and review comments, numbered, the comments on lines too" "prv | python3 -c \"import json,sys; v=json.load(sys.stdin); sys.exit(0 if v['body']=='It reads PORT.' and v['ncomments']==2 and v['comments']=='1. bo (review): Add a test.\n2. src/app.js, line 2 (bo): Use 8080 here.\n' else 1)\""
RV=$(api /api/prs/thread "{\"id\":$PR,\"number\":12,\"kind\":\"review\"}" | num id)
for i in $(seq 1 40); do said $RV 'On pull request #12' && break; sleep 0.25; done; sleep 1; wait_idle $RV >/dev/null
ok "review it: a worktree thread on its branch, read-only, titled; checked out there; then the desktop's request" "api '/api/thread?id=$RV' | python3 -c \"import json,sys; t=json.load(sys.stdin); sys.exit(0 if t['title']=='PR #12 review: Fix the port' else 1)\" && api /api/threads | python3 -c \"import json,sys; t=[x for x in json.load(sys.stdin) if x['id']==$RV][0]; sys.exit(0 if t['mode']=='plan' and t['folder']!='$T/prr' else 1)\" && said $RV 'On pull request #12.s branch.' && said $RV 'Review pull request #12, ..Fix the port.. by ana; you.re on its branch.'"
AD=$(api /api/prs/thread "{\"id\":$PR,\"number\":12,\"kind\":\"address\"}" | num id)
for i in $(seq 1 40); do said $AD 'Address the review comments' && break; sleep 0.25; done; wait_idle $AD >/dev/null
ok "address its review comments: each one, numbered, in the request" "said $AD 'Address the review comments on pull request #12' && said $AD '2. src/app.js, line 2 (bo): Use 8080 here.'"
ok "refused, said why: not in the list; a kind it doesn't know; nothing to address" "api /api/prs/thread '{\"id\":$PR,\"number\":99,\"kind\":\"review\"}' | grep -q 'isn.t in the list' && api /api/prs/thread '{\"id\":$PR,\"number\":12,\"kind\":\"merge\"}' | grep -q 'Which' && api /api/prs/thread '{\"id\":$PR,\"number\":13,\"kind\":\"address\"}' | grep -q 'no review comments'"
cat > "$T/prpage.py" <<PY
from playwright.sync_api import sync_playwright
with sync_playwright() as p:
    b = p.chromium.launch(); pg = b.new_page(viewport={"width": 420, "height": 900})
    pg.goto("http://127.0.0.1:$PORT/?t=$TOK"); pg.wait_for_selector("[data-id='$PR']", timeout=8000); pg.click("[data-id='$PR']"); pg.wait_for_selector("#prsbtn", timeout=8000)
    pg.click("#prsbtn"); pg.wait_for_selector("[data-pr='12']", timeout=10000)
    print("LIST", pg.inner_text("#prs").replace("\n", " | "))
    pg.click("[data-pr='12']"); pg.wait_for_selector("[data-prk='address']", timeout=10000)
    print("VIEW", pg.inner_text("#prview").replace("\n", " | ")); b.close()
PY
python3 "$T/prpage.py" > "$T/prpage.txt" 2>&1
ok "the remote page: Pull requests, the list; one's description, its review comments and the three" "grep -q 'LIST Pull requests.*#12 Fix the port.*ana.*fix-port.*changes requested' '$T/prpage.txt' && grep -q 'VIEW #12 Fix the port | It reads PORT.*Add a test.*Check it out in a thread.*Have the agent review it.*Have the agent address its review comments' '$T/prpage.txt'"
if [ -f "$T/gh.keep2" ]; then cp "$T/gh.keep2" "$T/bin/gh"; else rm -f "$T/bin/gh"; fi
# --- a thread's spending limit (roadmap 108): set; the warning at 80%; the limit reached; nothing more sent until it's raised ---
mkdir -p "$T/bud" && (cd "$T/bud" && git init -q)
BU=$(api /api/new "{\"folder\":\"$T/bud\"}" | num id)
ok "a limit set: said, with what's spent" "api /api/thread/budget '{\"id\":$BU,\"budget\":0.03}' | grep -q true && said $BU 'Spending limit: .0.03 (.0.00 spent so far).'"
for k in 1 2 3; do api /api/send "{\"id\":$BU,\"text\":\"step $k\"}" >/dev/null; sleep 1; wait_idle $BU >/dev/null; done
ok "the warning at 80%, then the limit reached, each said once" "said $BU 'This thread has used 80% of its spending limit (.0.02 of .0.03).' && said $BU 'This thread reached its spending limit (.0.03; .0.04 spent): nothing more is sent until you raise it.' && [ \$(api '/api/thread?id=$BU' | grep -o 'used 80%' | wc -l) = 1 ]"
ok "at the limit: a message refused, said why (409); nothing sent" "[ \$(curl -s -o /dev/null -w '%{http_code}' -H 'Authorization: Bearer $TOK' -d '{\"id\":'$BU',\"text\":\"one more\"}' http://127.0.0.1:$PORT/api/send) = 409 ] && api /api/send '{\"id\":$BU,\"text\":\"one more\"}' | grep -q 'Not sent: this thread has reached its spending limit' && ! said $BU 'one more'"
CYB=$(api /api/people/add '{"name":"Cyb"}' | python3 -c "import json,sys; print(json.load(sys.stdin)['token'])")
api /api/share "{\"id\":$BU,\"level\":\"control\"}" >/dev/null
ok "a teammate with control can't raise it" "! as $CYB /api/thread/budget '{\"id\":$BU,\"budget\":5}' | grep -q true && as $CYB /api/send '{\"id\":$BU,\"text\":\"x\"}' | grep -q 'spending limit'"
api /api/share "{\"id\":$BU,\"level\":\"private\"}" >/dev/null
api /api/thread/budget "{\"id\":$BU,\"budget\":1}" >/dev/null
api /api/send "{\"id\":$BU,\"text\":\"go on now\"}" >/dev/null; sleep 1; wait_idle $BU >/dev/null
ok "raised: it goes on" "said $BU 'go on now' && said $BU 'Spending limit: .1.00'"
cat > "$T/budpage.py" <<PY
from playwright.sync_api import sync_playwright
with sync_playwright() as p:
    b = p.chromium.launch(); pg = b.new_page(viewport={"width": 420, "height": 900})
    pg.goto("http://127.0.0.1:$PORT/?t=$TOK"); pg.wait_for_selector("[data-id='$BU']", timeout=8000); pg.click("[data-id='$BU']"); pg.wait_for_selector("#budset", timeout=8000)
    print("BOX", pg.inner_text("#budgetbox").replace("\n", " | "))
    pg.fill("#budin", "2.5"); pg.click("#budset"); pg.wait_for_timeout(2000)
    print("AFTER", pg.inner_text("#budgetbox").replace("\n", " | ")); b.close()
PY
python3 "$T/budpage.py" > "$T/budpage.txt" 2>&1
ok "the remote page: what's spent and the limit; set there" "grep -q 'BOX .0.0[0-9] spent of a .1.00 limit' '$T/budpage.txt' && grep -q 'AFTER .0.0[0-9] spent of a .2.50 limit' '$T/budpage.txt' && said $BU 'Spending limit: .2.50'"
kill -TERM $SPID; wait $SPID 2>/dev/null
start
ok "after a restart: kept" "api '/api/thread?id=$BU' | python3 -c \"import json,sys; sys.exit(0 if json.load(sys.stdin)['budget']==2.5 else 1)\""
# --- "Ask the agent to fix this" (roadmap 109): a step that failed, offered; sent with its error quoted; gone once you move on ---
mkdir -p "$T/fixt" && (cd "$T/fixt" && git init -q)
FX=$(api /api/new "{\"folder\":\"$T/fixt\"}" | num id)
ok "nothing failed: nothing to hand over, said" "api /api/fix '{\"id\":$FX}' | grep -q 'Nothing failed'"
api /api/send "{\"id\":$FX,\"text\":\"run the failing build\"}" >/dev/null; sleep 1; wait_idle $FX >/dev/null
ok "a step that failed: offered, with its error" "api '/api/thread?id=$FX' | python3 -c \"import json,sys; sys.exit(0 if json.load(sys.stdin).get('fix_offer','').startswith('npm ERR! build failed') else 1)\""
api /api/fix "{\"id\":$FX}" >/dev/null; sleep 1; wait_idle $FX >/dev/null
ok "...sent as your next message, the error quoted, in the desktop's words; offered no more" "said $FX 'This error came up:' && said $FX 'npm ERR! build failed: src/app.js:2 SyntaxError: Unexpected token' && said $FX 'Please find the cause and fix it.' && ! api '/api/thread?id=$FX' | grep -q '\"fix_offer\"'"
cat > "$T/fixpage.py" <<PY
from playwright.sync_api import sync_playwright
with sync_playwright() as p:
    b = p.chromium.launch(); pg = b.new_page(viewport={"width": 420, "height": 900})
    pg.goto("http://127.0.0.1:$PORT/?t=$TOK"); pg.wait_for_selector("[data-id='$FX']", timeout=8000); pg.click("[data-id='$FX']"); pg.wait_for_selector("#box", timeout=8000)
    pg.fill("#box", "run the failing build"); pg.click("#send"); pg.wait_for_selector("#fixbtn", timeout=15000)
    print("BTN", pg.inner_text("#fixbtn"), pg.get_attribute("#fixbtn", "title")); pg.click("#fixbtn"); pg.wait_for_timeout(2500)
    print("GONE", pg.query_selector("#fixbtn") is None); b.close()
PY
python3 "$T/fixpage.py" > "$T/fixpage.txt" 2>&1
ok "the remote page: Ask the agent to fix this, named by its error; sent; gone" "grep -q 'BTN Ask the agent to fix this npm ERR! build failed' '$T/fixpage.txt' && grep -q 'GONE True' '$T/fixpage.txt' && api '/api/thread?id=$FX' | python3 -c \"import json,sys; sys.exit(0 if json.load(sys.stdin)['markdown'].count('This error came up') == 2 else 1)\""
# --- cost and cache (roadmap 110): every turn's tokens recorded; the report, as the desktop writes it ---
mkdir -p "$T/ins" && (cd "$T/ins" && git init -q)
IN=$(api /api/new "{\"folder\":\"$T/ins\"}" | num id)
ok "no turns yet: said" "api '/api/insights?id=$IN' | grep -q 'No finished turns yet.'"
for k in 1 2; do api /api/send "{\"id\":$IN,\"text\":\"turn $k\"}" >/dev/null; sleep 1; wait_idle $IN >/dev/null; done; sleep 2
ins() { api "/api/insights?id=$IN" | python3 -c "import json,sys; print(json.load(sys.stdin)['markdown'])"; }
ok "each turn's tokens and cost, the share from the cache, a row each" "ins | grep -q '^\*\*2 turns\*\*' && ins | grep -q 'from the cache' && [ \$(ins | grep -c '| 1.2k | 4.0k | 0.0k | 0.3k | \$0.012 |') = 2 ]"
ok "...recorded with the spending history, in the desktop's record's names" "grep -q '\"in\":1200,\"cached\":4000,\"cache_write\":0,\"out\":300' '$T/data/'*.turns.jsonl"
cat > "$T/inspage.py" <<PY
from playwright.sync_api import sync_playwright
with sync_playwright() as p:
    b = p.chromium.launch(); pg = b.new_page(viewport={"width": 420, "height": 900})
    pg.goto("http://127.0.0.1:$PORT/?t=$TOK"); pg.wait_for_selector("[data-id='$IN']", timeout=8000); pg.click("[data-id='$IN']"); pg.wait_for_selector("#insbtn", timeout=8000)
    pg.click("#insbtn"); pg.wait_for_selector("#instext", timeout=8000); pg.wait_for_timeout(800)
    print("DOC", pg.inner_text("#instext").replace("\n", " | ")); print("TABLE", len(pg.query_selector_all("#instext table tr"))); b.close()
PY
python3 "$T/inspage.py" > "$T/inspage.txt" 2>&1
ok "the remote page: Cost and cache, the report" "grep -q 'DOC .*Cost and cache.*2 turns.*from the cache' '$T/inspage.txt' && grep -q 'TABLE 3' '$T/inspage.txt'"
# --- what to do next (roadmap 111): after a turn, from what's known; best first; one done; gone once you move on ---
mkdir -p "$T/nxt" && (cd "$T/nxt" && git init -q && echo a > a.txt && printf 'fake_*\n' > .gitignore && git add a.txt .gitignore && git -c user.email=t@t -c user.name=t commit -qm one)
NX=$(api /api/new "{\"folder\":\"$T/nxt\"}" | num id)
nxj() { api "/api/thread?id=$NX" | python3 -c "import json,sys; j=json.load(sys.stdin); print(eval(sys.argv[1]))" "$1"; }
api /api/send "{\"id\":$NX,\"text\":\"look around\"}" >/dev/null; sleep 1; wait_idle $NX >/dev/null; sleep 2
ok "nothing changed: nothing to suggest" "[ \"\$(nxj 'j.get(\"next\")')\" = None ]"
echo '{}' > "$T/nxt/package.json"; echo 'KEY=1' > "$T/nxt/.env"; printf '# Spec\n\n- [x] one\n- [ ] Add the login page\n' > "$T/nxt/SPEC.md"
api /api/send "{\"id\":$NX,\"text\":\"look again\"}" >/dev/null; sleep 1; wait_idle $NX >/dev/null; sleep 2
ok "after a turn: the tests, the risky change, the spec's next item, best first, in the desktop's words; the chip" "[ \"\$(nxj '[x[\"kind\"] + \":\" + x[\"label\"] for x in j[\"next\"]]')\" = \"['tests:Run the tests (npm test)', 'risk:Review the risky change: a secrets file (.env)', 'spec:Next in the spec: Add the login page']\" ] && [ \"\$(nxj 'j[\"next_chip\"]')\" = 'Next: Run the tests (npm test)  (+2)' ]"
ok "what isn't due, or is yours to do, refused, said why" "api /api/next '{\"id\":$NX,\"kind\":\"commit\"}' | grep -q \"isn't due\" && api /api/next '{\"id\":$NX,\"kind\":\"risk\"}' | grep -q 'yours to do' && api /api/next '{\"id\":$NX,\"kind\":\"nope\"}' | grep -q 'Which one'"
api /api/next "{\"id\":$NX,\"kind\":\"tests\"}" >/dev/null; sleep 0.3
ok "the tests asked of the agent, as the desktop asks; the steps gone once sent" "said $NX 'Run the tests (npm test) and fix anything that fails.' && [ \"\$(nxj 'j.get(\"next\")')\" = None ]"
wait_idle $NX >/dev/null; sleep 2
cat > "$T/nxpage.py" <<PY
from playwright.sync_api import sync_playwright
with sync_playwright() as p:
    b = p.chromium.launch(); pg = b.new_page(viewport={"width": 420, "height": 900})
    pg.goto("http://127.0.0.1:$PORT/?t=$TOK"); pg.wait_for_selector("[data-id='$NX']", timeout=8000); pg.click("[data-id='$NX']"); pg.wait_for_selector("#nextchip", timeout=8000)
    print("CHIP", pg.inner_text("#nextchip")); pg.click("#nextchip"); pg.wait_for_selector("[data-next]", timeout=5000)
    print("LIST", " | ".join(x.inner_text() for x in pg.query_selector_all("[data-next]")))
    pg.click("[data-next='2']"); pg.wait_for_timeout(400)
    print("GONE", pg.query_selector("#nextchip") is None); pg.wait_for_timeout(2000); b.close()
PY
python3 "$T/nxpage.py" > "$T/nxpage.txt" 2>&1
ok "the remote page: the chip; its list; the spec's next item sent from it" "grep -q 'CHIP ▸ Next: Run the tests (npm test) *(+2)' '$T/nxpage.txt' && grep -q 'LIST Run the tests (npm test) | Review the risky change: a secrets file (.env) | Next in the spec: Add the login page' '$T/nxpage.txt' && grep -q 'GONE True' '$T/nxpage.txt' && said $NX 'Work on the next item of the project spec'"
# --- sharpen what you typed (roadmap 112): a helper writes a clear brief, for you to check; the plain-language tightening apart ---
SH=$(api /api/new "{\"folder\":\"$T/nxt\"}" | num id)
ok "sharpen: a request too short, refused, said why" "api /api/sharpen '{\"id\":$SH,\"text\":\"fix\"}' | grep -q 'Type a request first'"
api /api/sharpen "{\"id\":$SH,\"text\":\"pls look at the port thing, sharpened\"}" > "$T/sh.json"
for i in $(seq 1 40); do api "/api/sharpen?id=$SH" | grep -q '"state":"done"' && break; sleep 0.3; done
ok "sharpen: the brief, its fence taken off, for you to check" "grep -q working '$T/sh.json' && api '/api/sharpen?id=$SH' | python3 -c \"import json,sys; o=json.load(sys.stdin); sys.exit(0 if o['state']=='done' and o['text']=='Find where the project sets the port.\\n\\nAcceptance criteria:\\n- the port is named, with its file' else 1)\""
ok "sharpen: the helper asked as the desktop asks, read-only, without the plain-language rules" "INL 'pls look at the port thing, sharpened' '\"clear brief for a coding agent\" in L[-1] and \"Acceptance criteria:\" in L[-1] and \"Plain-language mode\" not in L[-1]'"
ok "sharpen: the helper isn't a thread; the thread's own conversation untouched; the tightening's state apart" "! api /api/threads | grep -q 'Sharpening for thread' && [ \"\$(api \"/api/thread?id=$SH\" | python3 -c 'import json,sys; print(len(json.load(sys.stdin)[\"requests\"]))')\" = 0 ] && api '/api/plain/tighten?id=$SH' | grep -q '\"state\":\"none\"'"
cat > "$T/shpage.py" <<PY
from playwright.sync_api import sync_playwright
with sync_playwright() as p:
    b = p.chromium.launch(); pg = b.new_page(viewport={"width": 420, "height": 900})
    pg.goto("http://127.0.0.1:$PORT/?t=$TOK"); pg.wait_for_selector("[data-id='$SH']", timeout=8000); pg.click("[data-id='$SH']"); pg.wait_for_selector("#box", state="visible", timeout=8000)
    pg.fill("#box", "short"); pg.click("#shbtn"); print("MENU", " | ".join(x.inner_text() for x in pg.query_selector_all("[data-sh]")), pg.get_attribute("#shbtn", "aria-expanded"))
    pg.click("[data-sh='sharpen']"); pg.wait_for_timeout(300); print("SHORT", pg.inner_text("#shbox [role=status]"))
    pg.fill("#box", "the port thing again, from the page"); pg.click("[data-sh='sharpen']")
    pg.wait_for_function("document.getElementById('box').value.startsWith('Find where')", timeout=15000)
    print("BOX", repr(pg.input_value("#box"))); print("SAID", pg.inner_text("#shbox [role=status]"))
    pg.click("#shback"); print("BACK", repr(pg.input_value("#box")), pg.is_hidden("#shbox")); b.close()
PY
python3 "$T/shpage.py" > "$T/shpage.txt" 2>&1
ok "the remote page: Sharpen and Tighten beside Send; too short, said; the brief in the box; your own words back" "grep -q 'MENU Sharpen: a clear brief | Tighten to plain language true' '$T/shpage.txt' && grep -q 'SHORT Type a request first, then sharpen it' '$T/shpage.txt' && grep -qF \"BOX 'Find where the project sets the port.\\\\n\\\\nAcceptance criteria:\" '$T/shpage.txt' && grep -q 'SAID Sharpened: check it, then send.' '$T/shpage.txt' && grep -q \"BACK 'the port thing again, from the page' True\" '$T/shpage.txt'"
# --- a project's test command (roadmap 113): the guess; set; run after a turn that changed files; said as the desktop says it ---
mkdir -p "$T/tst" && (cd "$T/tst" && git init -q && echo '{}' > package.json && printf 'fake_*\n' > .gitignore && git add . && git -c user.email=t@t -c user.name=t commit -qm one)
TS=$(api /api/new "{\"folder\":\"$T/tst\"}" | num id)
ok "test command: none; a guess from the project's files" "api '/api/tests?id=$TS' | grep -q '\"command\":\"\",\"guess\":\"npm test\"' && api '/api/thread?id=$TS' | grep -q '\"test_guess\":\"npm test\"'"
api /api/send "{\"id\":$TS,\"text\":\"touch a file\"}" >/dev/null; sleep 1; wait_idle $TS >/dev/null; sleep 2
ok "test command: none set, nothing runs" "! said $TS 'Tests passed' && ! said $TS 'Tests failed'"
ok "test command: what isn't one, refused" "api /api/tests '{\"id\":$TS}' | grep -q 'The command' && api /api/tests '{\"id\":$TS,\"command\":\"a\\nb\"}' | grep -q 'One line'"
ok "test command: set (trimmed), kept in tests.json, said in the thread" "api /api/tests '{\"id\":$TS,\"command\":\"  test -f touched.txt && echo all good  \"}' | grep -q '\"command\":\"test -f touched.txt && echo all good\"' && grep -q 'all good' '$T/data/tests.json' && said $TS 'is now test -f touched.txt' && api '/api/thread?id=$TS' | grep -q '\"test_command\":\"test -f touched.txt'"
api /api/send "{\"id\":$TS,\"text\":\"touch a file again\"}" >/dev/null; sleep 1; wait_idle $TS >/dev/null
for i in $(seq 1 30); do said $TS 'Tests passed' && break; sleep 0.3; done
ok "test command: run after a turn that changed files, said as the desktop says it" "said $TS 'Tests passed (test -f touched.txt && echo all good, '"
api /api/tests "{\"id\":$TS,\"command\":\"echo 2 failing; exit 3\"}" >/dev/null; echo more > "$T/tst/b.txt"
api /api/send "{\"id\":$TS,\"text\":\"look around\"}" >/dev/null; sleep 1; wait_idle $TS >/dev/null
for i in $(seq 1 30); do said $TS 'Tests failed' && break; sleep 0.3; done
ok "test command: a failure, with its last lines; it can go to the agent" "said $TS 'Tests failed (echo 2 failing; exit 3, exit 3, ' && said $TS '2 failing' && api '/api/thread?id=$TS' | grep -q '\"fix_offer\":\"Tests failed'"
cat > "$T/tspage.py" <<PY
from playwright.sync_api import sync_playwright
with sync_playwright() as p:
    b = p.chromium.launch(); pg = b.new_page(viewport={"width": 420, "height": 900})
    pg.goto("http://127.0.0.1:$PORT/?t=$TOK"); pg.wait_for_selector("[data-id='$TS']", timeout=8000); pg.click("[data-id='$TS']"); pg.wait_for_selector("#testsin", timeout=8000)
    print("LABEL", pg.inner_text("#testsbox label"), "VALUE", pg.input_value("#testsin"))
    pg.fill("#testsin", "npm run check"); pg.click("#testsset"); pg.wait_for_timeout(1200); b.close()
PY
python3 "$T/tspage.py" > "$T/tspage.txt" 2>&1
ok "the remote page: the test command beside the thread's other settings; set from it" "grep -q 'LABEL Test command: it runs after a turn that changes files VALUE echo 2 failing; exit 3' '$T/tspage.txt' && api '/api/tests?id=$TS' | grep -q '\"command\":\"npm run check\"'"
ok "test command: none again" "api /api/tests '{\"id\":$TS,\"command\":\"\"}' | grep -q '\"command\":\"\",\"guess\":\"npm test\"' && said $TS 'has no test command now' && ! grep -q 'tst' '$T/data/tests.json'"
# --- scheduled automations (roadmap 114): the server's automations.md, in the desktop's format; run on schedule or now; a quiet result set aside, the rest need you ---
ok "automations: none yet, the desktop's starter file written" "api /api/automations | grep -q 'Morning issue triage (example)' && grep -q '^## Morning issue triage' '$T/data/automations.md'"
mkdir -p "$T/au" && (cd "$T/au" && git init -q)
printf '## Quiet check\nfolder: %s\nagent: claude\nschedule: every 5m\n---\nsay nothing to report about {{folder}}\n## Report\nfolder: %s\nschedule: daily 09:00\nenabled: yes\n---\nlook at the issues\n## Broken\nfolder: /nope/nowhere\nschedule: sometimes\n---\nx\n' "$T/au" "$T/au" > "$T/data/automations.md"
auj() { api /api/automations | python3 -c "import json,sys; L={a['name']:a for a in json.load(sys.stdin)['automations']}; print(eval(sys.argv[1]))" "$1"; }
ok "automations: listed, each with its schedule, when next, and what's wrong with one that can't run" "[ \"\$(auj 'sorted(L)')\" = \"['Broken', 'Quiet check', 'Report']\" ] && [ \"\$(auj 'L[\"Quiet check\"][\"enabled\"] and L[\"Report\"][\"next_run\"] > 0 and \"next_run\" not in L[\"Broken\"]')\" = True ] && auj 'L[\"Broken\"][\"wrong\"]' | grep -q \"schedule isn't one\""
ok "automations: one that can't run, refused, said why; one that isn't there" "api /api/automations/run '{\"name\":\"Broken\"}' | grep -q \"schedule isn't one\" && api /api/automations/run '{\"name\":\"Nope\"}' | grep -q 'No automation by that name'"
AQ=$(api /api/automations/run '{"name":"Quiet check"}' | num thread)
wait_idle $AQ >/dev/null; sleep 1
ok "automations: run now: its thread, the prompt with the quiet line, its placeholders filled" "INL 'say nothing to report about $T/au' '\"reply with exactly NOTHING_TO_REPORT and nothing else\" in L[-1] and \"scheduled automation\" in L[-1] and \"Quiet check\" in L[-1]'"
ok "automations: a quiet result set aside, said; out of the list of threads" "said $AQ 'Nothing to report: set aside.' && ! api /api/threads | python3 -c \"import json,sys; sys.exit(0 if any(x['id']==$AQ for x in json.load(sys.stdin)) else 1)\" && [ \"\$(auj 'L[\"Quiet check\"][\"last_result\"]')\" = 'nothing to report' ]"
AR=$(api /api/automations/run '{"name":"Report"}' | num thread)
for i in $(seq 1 60); do api /api/threads | python3 -c "import json,sys; sys.exit(0 if [x['busy'] for x in json.load(sys.stdin) if x['id']==$AR]==[False] else 1)" && break; sleep 0.3; done; sleep 1   # (not the thread itself: opening it is seeing it)
ok "automations: the rest need you, until it's opened" "api /api/threads | python3 -c \"import json,sys; sys.exit(0 if [x.get('auto_look') for x in json.load(sys.stdin) if x['id']==$AR]==[True] else 1)\" && said $AR 'Automation finished: worth a look.' && ! api /api/threads | grep -q auto_look && [ \"\$(auj 'L[\"Report\"][\"last_result\"] + str(L[\"Report\"][\"thread\"])')\" = \"reported$AR\" ]"
ok "automations: turned off and on, in the file" "api /api/automations/enable '{\"name\":\"Report\",\"on\":false}' | grep -q '\"name\":\"Report\"' && python3 -c \"import sys; s=open('$T/data/automations.md').read(); sys.exit(0 if '## Report\nfolder: $T/au\nschedule: daily 09:00\nenabled: no\n' in s else 1)\" && [ \"\$(auj 'L[\"Report\"][\"enabled\"]')\" = False ] && api /api/automations/enable '{\"name\":\"Report\",\"on\":true}' >/dev/null && [ \"\$(auj 'L[\"Report\"][\"enabled\"]')\" = True ]"
python3 -c "import json,time; p='$T/data/automations.json'; j=json.load(open(p)); j['Quiet check']['last']=time.time()-400; json.dump(j,open(p,'w'))"
for i in $(seq 1 45); do [ "$(api /api/automations | python3 -c "import json,sys; print([a.get('thread') for a in json.load(sys.stdin)['automations'] if a['name']=='Quiet check'][0])")" != "$AQ" ] && break; sleep 1; done
ok "automations: due on its schedule, run by the server on its own" "[ \"\$(auj 'L[\"Quiet check\"][\"thread\"]')\" != '$AQ' ]"
cat > "$T/aupage.py" <<PY
from playwright.sync_api import sync_playwright
with sync_playwright() as p:
    b = p.chromium.launch(); pg = b.new_page(viewport={"width": 420, "height": 900})
    pg.goto("http://127.0.0.1:$PORT/?t=$TOK"); pg.wait_for_selector("#au:not(.hide)", timeout=8000); pg.click("#au"); pg.wait_for_selector(".auto", timeout=8000)
    print("NAMES", " | ".join(x.inner_text() for x in pg.query_selector_all(".auto b")))
    print("BROKEN", pg.query_selector_all(".auto")[2].inner_text().replace("\n", " / "))
    pg.click("[data-aue='1']"); pg.wait_for_timeout(800); print("OFF", pg.query_selector_all(".auto")[1].inner_text().replace("\n", " / "))
    pg.click("[data-aur='1']"); pg.wait_for_selector("#box", state="visible", timeout=8000); print("OPENED", pg.inner_text("#title")); b.close()
PY
python3 "$T/aupage.py" > "$T/aupage.txt" 2>&1
ok "the remote page: Automations, each with what's wrong or when next; one turned off; one run, its thread opened" "grep -q 'NAMES Quiet check | Report | Broken' '$T/aupage.txt' && grep -q \"BROKEN Broken.*schedule isn't one\" '$T/aupage.txt' && grep -q 'OFF Report / daily 09:00 · claude · au · off / Last: .*, reported' '$T/aupage.txt' && grep -q 'OPENED ⏰ Report (' '$T/aupage.txt'"
# --- phone notifications (roadmap 115): through ntfy or Telegram (a stand-in for both), in the desktop's words ---
pkill -f "fake_push.py 38897" 2>/dev/null; sleep 0.3
python3 tests/fake_push.py 38897 "$T/push.log" >/dev/null 2>&1 & PUSHPID=$!; sleep 0.5
pushed() { python3 -c "import json,sys; L=[json.loads(l) for l in open('$T/push.log')] if __import__('os').path.exists('$T/push.log') else []; sys.exit(0 if eval(sys.argv[1]) else 1)" "$1"; }
ok "notify: off to begin with; a test refused while off" "api /api/notify | grep -q '\"service\":\"off\"' && api /api/notify/test '{}' | grep -q 'Phone notifications are off'"
ok "notify: what isn't a service, or an address, refused" "api /api/notify '{\"service\":\"pigeon\"}' | grep -q 'off, ntfy or telegram' && api /api/notify '{\"service\":\"ntfy\",\"ntfy\":\"ntfy.sh/x\"}' | grep -q \"ntfy's address\""
api /api/notify '{"service":"ntfy","ntfy":"http://127.0.0.1:38897/c3topic"}' >/dev/null
api /api/notify/test '{}' >/dev/null
for i in $(seq 1 30); do api /api/notify | grep -q '"state":"sent"' && break; sleep 0.3; done
ok "notify: a test through ntfy, sent, and said" "api /api/notify | grep -q '\"said\":\"Sent.\"' && pushed 'any(x[\"path\"]==\"/c3topic\" and x[\"title\"]==\"c3code: a test\" for x in L)' && [ \"\$(stat -c %a '$T/data/notify.json')\" = 600 ]"
mkdir -p "$T/nf" && (cd "$T/nf" && git init -q)
NF=$(api /api/new "{\"folder\":\"$T/nf\"}" | num id)
api /api/send "{\"id\":$NF,\"text\":\"hello from the phone test\"}" >/dev/null; sleep 1; wait_idle $NF >/dev/null
for i in $(seq 1 20); do pushed 'any("finished its turn" in x["body"] for x in L)' && break; sleep 0.3; done
ok "notify: a finished turn, pushed in the desktop's words" "pushed 'any(x[\"title\"]==\"c3code: hello from the phone test\" and x[\"body\"]==\"Claude finished its turn.\" and x[\"tags\"]==\"white_check_mark\" for x in L)'"
mkdir -p "$T/nf2" && (cd "$T/nf2" && git init -q)
NX2=$(api /api/new "{\"folder\":\"$T/nf2\",\"agent\":\"codex\"}" | num id)
api /api/send "{\"id\":$NX2,\"text\":\"do the task\"}" >/dev/null
wait_appr $NX2; sleep 1
ok "notify: a thread that needs you" "pushed 'any(x[\"body\"]==\"Codex needs your approval\" and x[\"tags\"]==\"raising_hand\" for x in L)'"
api /api/approve "{\"id\":$NX2,\"choice\":0}" >/dev/null; sleep 0.5; wait_appr $NX2 && api /api/approve "{\"id\":$NX2,\"choice\":0}" >/dev/null; wait_idle $NX2 >/dev/null
api /api/notify '{"finished":false}' >/dev/null; N0=$(wc -l < "$T/push.log")
api /api/send "{\"id\":$NF,\"text\":\"and again\"}" >/dev/null; sleep 1; wait_idle $NF >/dev/null; sleep 1
ok "notify: a finished turn, not when that's turned off" "[ \$(wc -l < '$T/push.log') = $N0 ]"
api /api/automations/run '{"name":"Report"}' >/dev/null
for i in $(seq 1 30); do pushed 'any("automation finished: Report" in x["body"] for x in L)' && break; sleep 0.3; done
ok "notify: an automation with something to say" "pushed 'any(x[\"body\"].startswith(\"Claude automation finished: Report: \") for x in L)'"
# (quiet hours, roadmap 117: what happens in them held, a thread that needs you still sent, then one digest after)
ok "quiet hours: what isn't a range, refused" "api /api/notify '{\"quiet\":\"25:00-08:00\"}' | grep -q 'Quiet hours: from-to'"
api /api/notify '{"finished":true,"quiet":"00:00-23:59","quiet_urgent":true}' >/dev/null; N1=$(wc -l < "$T/push.log")
NF3=$(api /api/new "{\"folder\":\"$T/nf\"}" | num id)
api /api/send "{\"id\":$NF3,\"text\":\"in the quiet\"}" >/dev/null; sleep 1; wait_idle $NF3 >/dev/null; sleep 1
NQ=$(api /api/new "{\"folder\":\"$T/nf2\",\"agent\":\"codex\"}" | num id)
api /api/send "{\"id\":$NQ,\"text\":\"do the task\"}" >/dev/null; wait_appr $NQ; sleep 1
ok "quiet hours: a finished turn held; a thread that needs you still sent" "pushed 'not any(x[\"title\"]==\"c3code: in the quiet\" for x in L) and any(x[\"body\"]==\"Codex needs your approval\" for x in L[$N1:])' && api /api/notify | grep -q '\"quiet\":\"00:00-23:59\",\"quiet_urgent\":true,\"quiet_now\":true,\"held\":1'"
api /api/approve "{\"id\":$NQ,\"choice\":0}" >/dev/null; sleep 0.5; wait_appr $NQ && api /api/approve "{\"id\":$NQ,\"choice\":0}" >/dev/null; wait_idle $NQ >/dev/null; sleep 1
api /api/notify '{"quiet":""}' >/dev/null
for i in $(seq 1 40); do pushed 'L[-1]["title"]=="c3code: a digest"' && break; sleep 0.5; done
ok "quiet hours over: one digest, in the desktop's words" "pushed 'L[-1][\"title\"]==\"c3code: a digest\" and L[-1][\"body\"].startswith(\"While you were away: \") and \"finished\" in L[-1][\"body\"] and L[-1][\"tags\"]==\"sunrise\"' && ! api /api/notify | grep -q '\"held\"'"
TN=$(api /api/people/add '{"name":"Nia"}' | num token)   # (a teammate of its own: the data folder was started again above)
api /api/notify '{"service":"telegram","telegram_token":"123:ABC","telegram_chat":"42"}' >/dev/null
ok "notify: Telegram's token kept for the owner alone, never sent back" "api /api/notify | grep -q '\"telegram_token_set\":true' && ! api /api/notify | grep -q '123:ABC' && grep -q '123:ABC' '$T/data/notify.json' && [ \"\$(stat -c %a '$T/data/notify.json')\" = 600 ]"
kill -TERM $SPID; wait $SPID 2>/dev/null
python3 -c "import json; p='$T/data/notify.json'; j=json.load(open(p)); j['telegram_api']='http://127.0.0.1:38897'; json.dump(j,open(p,'w'))"
start
api /api/notify/test '{}' >/dev/null
for i in $(seq 1 30); do api /api/notify | grep -q '"state":"sent"' && break; sleep 0.3; done
ok "notify: through Telegram (after a restart: kept)" "pushed 'any(x[\"path\"]==\"/bot123:ABC/sendMessage\" and json.loads(x[\"body\"])[\"chat_id\"]==\"42\" and json.loads(x[\"body\"])[\"text\"].startswith(\"c3code: a test\") for x in L)'"
ok "notify and automations: the server's owner's alone" "as $TN /api/notify | grep -q 'Only the server.s owner' && as $TN /api/notify/test '{}' | grep -q 'Only the server.s owner' && as $TN /api/automations | grep -q 'Only the server.s owner'"
kill $PUSHPID 2>/dev/null
# --- Linear (roadmap 116): connected with a key, your issues, a thread from one (In Progress), its pull request attached (In Review) ---
python3 tests/fake_linear.py 38896 "$T/linear.log" >/dev/null 2>&1 & LINPID=$!; sleep 0.5
linlog() { python3 -c "import json,sys,os; L=[json.loads(l) for l in open('$T/linear.log')] if os.path.exists('$T/linear.log') else []; sys.exit(0 if eval(sys.argv[1]) else 1)" "$1"; }
ok "Linear: not connected; the issues refused till it is" "api /api/linear | grep -q '\"connected\":false' && api /api/linear/issues | grep -q \"Linear isn't connected\""
api /api/linear '{"key":"lin_api_wrong"}' >/dev/null
for i in $(seq 1 30); do api /api/linear | grep -q '"checking"' || break; sleep 0.3; done
ok "Linear: a key it doesn't take, said; not kept" "api /api/linear | grep -q \"Linear didn't take that key\" && api /api/linear | grep -q '\"connected\":false' && [ ! -e '$T/data/linear.json' ]"
api /api/linear '{"key":"lin_api_testkey"}' >/dev/null
for i in $(seq 1 30); do api /api/linear | grep -q '"checking"' || break; sleep 0.3; done
ok "Linear: connected, as whom; the key kept for the owner alone, never sent back" "api /api/linear | grep -q '\"connected\":true,\"name\":\"Test User\"' && ! api /api/linear | grep -q lin_api_testkey && grep -q lin_api_testkey '$T/data/linear.json' && [ \"\$(stat -c %a '$T/data/linear.json')\" = 600 ]"
for i in $(seq 1 30); do api /api/linear/issues | grep -q '"issues"' && break; sleep 0.3; done
ok "Linear: your open issues" "api /api/linear/issues | python3 -c \"import json,sys; o=json.load(sys.stdin); sys.exit(0 if [(x['identifier'],x['state'],x['team']) for x in o['issues']]==[('ENG-42','Todo','ENG'),('ENG-43','Backlog','ENG')] else 1)\""
mkdir -p "$T/bin" && printf '#!/bin/sh\necho "https://github.com/o/r/pull/7"\n' > "$T/bin/gh" && chmod +x "$T/bin/gh"   # (the stand-in GitHub CLI again: the folder was started again above)
mkdir -p "$T/lin" && git init -q --bare "$T/lin/remote.git" && mkdir "$T/lin/app" && (cd "$T/lin/app" && git init -q -b main && git config user.email t@t && git config user.name T && printf 'fake_*\n' > .gitignore && echo v0 > a.txt && git add -A && git commit -qm init && git remote add origin "$T/lin/remote.git" && git push -q -u origin main 2>/dev/null)
ok "Linear: an issue that isn't one, refused" "api /api/linear/start '{\"issue\":\"ENG 42; rm\",\"folder\":\"$T/lin/app\"}' | grep -q 'Which issue'"
LT=$(api /api/linear/start "{\"issue\":\"ENG-42\",\"folder\":\"$T/lin/app\"}" | num thread)
for i in $(seq 1 40); do said $LT 'is In Progress' && break; sleep 0.3; done
wait_idle $LT >/dev/null
ok "Linear: a thread from an issue: its task the issue and its comments, In Progress, said; its title the issue's" "INL 'ENG-42' '\"Validate the PORT setting\" in L[-1] and \"Seen in production twice this week.\" in L[-1]' && linlog 'any(x[\"op\"]==\"move\" and x[\"issue\"]==\"ENG-42\" and x[\"state\"]==\"In Progress\" for x in L)' && said $LT 'Linear: ENG-42 is In Progress.' && api \"/api/thread?id=$LT\" | grep -q '\"title\":\"ENG-42: Validate the PORT setting\"' && api \"/api/thread?id=$LT\" | grep -q '\"linear\":\"ENG-42\"'"
echo change > "$T/lin/app/b.txt"
api /api/commit "{\"id\":$LT,\"action\":\"pr\",\"message\":\"Validate the port\"}" >/dev/null
for i in $(seq 1 60); do said $LT 'is In Review' && break; sleep 0.3; done
ok "Linear: its pull request opened from here: attached, In Review, said" "linlog 'any(x[\"op\"]==\"attach\" and x[\"issue\"]==\"ENG-42\" and x[\"url\"]==\"https://github.com/o/r/pull/7\" for x in L) and any(x[\"op\"]==\"move\" and x[\"state\"]==\"In Review\" for x in L)' && said $LT 'Linear: ENG-42 has the pull request (https://github.com/o/r/pull/7) and is In Review.'"
# (Linear's board, roadmap 119: imported as backlog cards, each once; a card started, In Progress; moved to Done, Done with a summary)
mkdir -p "$T/linb" && (cd "$T/linb" && git init -q && echo a > a.txt && git add a.txt && git -c user.email=t@t -c user.name=t commit -qm one)
ok "Linear's board: the folder it's for, refused when it isn't one" "api /api/linear/import '{\"folder\":\"/nope/nowhere\"}' | grep -q 'The folder the cards work in'"
api /api/linear/import "{\"folder\":\"$T/linb\"}" >/dev/null
for i in $(seq 1 30); do api /api/linear | grep -q '"importing"' || break; sleep 0.3; done
ok "Linear's board: your open issues as backlog cards, each once (one already a thread's left), said" "api /api/linear | grep -q 'Imported 1 Linear issue into the board' && api /api/board | python3 -c \"import json,sys; c=[x for x in json.load(sys.stdin)['cards'] if x.get('kind')=='backlog' and x.get('linear')]; sys.exit(0 if [x['linear'] for x in c]==['ENG-43'] and 'Log the port on start' in c[0]['text'] and c[0]['folder']=='$T/linb' else 1)\""
api /api/linear/import "{\"folder\":\"$T/linb\"}" >/dev/null
for i in $(seq 1 30); do api /api/linear | grep -q '"importing"' || break; sleep 0.3; done
ok "Linear's board: again, nothing twice" "api /api/linear | grep -q 'Imported 0 Linear issues'"
BI=$(api /api/board | python3 -c "import json,sys; print([x['index'] for x in json.load(sys.stdin)['cards'] if x.get('kind')=='backlog' and x.get('linear')=='ENG-43'][0])")
LB=$(api /api/board/move "{\"kind\":\"backlog\",\"index\":$BI,\"col\":\"Working\",\"agent\":\"claude\"}" | python3 -c "import json,sys; print(json.load(sys.stdin).get('thread', 0))")
for i in $(seq 1 30); do said $LB 'ENG-43 is In Progress' && break; sleep 0.3; done
wait_idle $LB >/dev/null
ok "Linear's board: a card started, its thread on the issue, In Progress" "said $LB 'Linear: ENG-43 is In Progress.' && api \"/api/thread?id=$LB\" | grep -q '\"linear\":\"ENG-43\"' && linlog 'any(x[\"op\"]==\"move\" and x[\"issue\"]==\"ENG-43\" and x[\"state\"]==\"In Progress\" for x in L)'"
api /api/board/move "{\"kind\":\"thread\",\"id\":$LB,\"col\":\"Done\"}" >/dev/null
for i in $(seq 1 30); do said $LB 'ENG-43 is Done' && break; sleep 0.3; done
ok "Linear's board: moved to Done, the issue Done with the desktop's comment" "said $LB 'Linear: ENG-43 is Done (with a summary comment).' && linlog 'any(x[\"op\"]==\"move\" and x[\"issue\"]==\"ENG-43\" and x[\"state\"]==\"Done\" for x in L) and any(x[\"op\"]==\"comment\" and x[\"issue\"]==\"ENG-43\" and x[\"body\"].startswith(\"Done in c3code\") for x in L)'"
cat > "$T/linpage.py" <<PY
from playwright.sync_api import sync_playwright
with sync_playwright() as p:
    b = p.chromium.launch(); pg = b.new_page(viewport={"width": 420, "height": 900})
    pg.goto("http://127.0.0.1:$PORT/?t=$TOK"); pg.wait_for_selector("#ln:not(.hide)", timeout=8000); pg.click("#ln"); pg.wait_for_selector(".issue", timeout=10000)
    print("WHO", pg.inner_text("#lnwho")); print("ISSUES", " | ".join(x.inner_text().replace("\n", " / ") for x in pg.query_selector_all(".issue")))
    pg.fill("#lnfolder", "$T/linb"); pg.click("#lnimp"); pg.wait_for_function("document.getElementById('lnimpsaid').textContent.startsWith('Imported')", timeout=15000); print("IMPORT", pg.inner_text("#lnimpsaid"))
    pg.fill("#lnfolder", "$T/lin/app"); pg.click("[data-lns='0']"); pg.wait_for_selector("#box", state="visible", timeout=8000); pg.wait_for_timeout(2500); print("OPENED", pg.inner_text("#title")); b.close()
PY
python3 "$T/linpage.py" > "$T/linpage.txt" 2>&1
ok "the remote page: Linear: as whom, your issues; one started in a folder, its thread opened" "grep -q 'WHO Connected as Test User' '$T/linpage.txt' && grep -q 'ISSUES ENG-42 / Validate the PORT setting / .*In Review / Start a thread$' '$T/linpage.txt' && grep -q 'OPENED ENG-42' '$T/linpage.txt' && grep -q 'IMPORT Imported 0 Linear issues into the board' '$T/linpage.txt'"
# (Linear and the spec, roadmap 122: open items sent once; an issue's sub-issues added; a thread's issue Done)
mkdir -p "$T/lins" && (cd "$T/lins" && git init -q && printf '# Spec\n\n- [x] Done already\n- [ ] Add the port check\n- [ ] Log the port\n' > SPEC.md)
LS=$(api /api/new "{\"folder\":\"$T/lins\"}" | num id)
ok "Linear and the spec: which team, asked" "api /api/linear/spec_send '{\"id\":$LS}' | grep -q 'Which team'"
api /api/linear/spec_send "{\"id\":$LS,\"team\":\"ENG\"}" >/dev/null
for i in $(seq 1 30); do said $LS 'from the spec' && break; sleep 0.3; done
ok "Linear and the spec: the open items sent as issues, said as the desktop says it" "said $LS 'Linear: 2 new issues in ENG from the spec' && linlog '[x[\"title\"] for x in L if x[\"op\"]==\"create\"]==[\"Add the port check\",\"Log the port\"]' && grep -q 'spec:$T/lins|Add the port check' '$T/data/linear_links.json'"
api /api/linear/spec_send "{\"id\":$LS,\"team\":\"ENG\"}" >/dev/null
for i in $(seq 1 30); do said $LS 'everything was copied before' && break; sleep 0.3; done
ok "Linear and the spec: again, none twice" "said $LS 'Linear: 0 new issues in ENG from the spec (everything was copied before)'"
api /api/linear/spec_add "{\"id\":$LS,\"issue\":\"ENG-42\"}" >/dev/null
for i in $(seq 1 30); do said $LS 'sub-issues of ENG-42' && break; sleep 0.3; done
ok "Linear and the spec: an issue's sub-issues added, ticked when done; said" "grep -qx -- '- \[ \] ENG-50: Reject non-numbers' '$T/lins/SPEC.md' && grep -qx -- '- \[x\] ENG-51: Reject out-of-range ports' '$T/lins/SPEC.md' && said $LS 'SPEC.md: 2 sub-issues of ENG-42 added.'"
ok "Linear: Done, refused for a thread not on an issue" "api /api/linear/done '{\"id\":$LS}' | grep -q \"isn't on a Linear issue\""
api /api/linear/done "{\"id\":$LT}" >/dev/null
for i in $(seq 1 30); do said $LT 'ENG-42 is Done' && break; sleep 0.3; done
ok "Linear: a thread's issue marked Done with the desktop's comment" "said $LT 'Linear: ENG-42 is Done (with a summary comment).' && linlog 'any(x[\"op\"]==\"move\" and x[\"issue\"]==\"ENG-42\" and x[\"state\"]==\"Done\" for x in L)'"
cat > "$T/linspec.py" <<PY
from playwright.sync_api import sync_playwright
with sync_playwright() as p:
    b = p.chromium.launch(); pg = b.new_page(viewport={"width": 420, "height": 900})
    pg.goto("http://127.0.0.1:$PORT/?t=$TOK"); pg.wait_for_selector("[data-id='$LS']", timeout=8000); pg.click("[data-id='$LS']"); pg.wait_for_selector("#lnsendbtn", timeout=8000)
    print("DONEBTN", pg.query_selector("#lndonebtn") is not None)
    pg.click("#lnsendbtn"); pg.fill("#lnsx", "ENG"); pg.click("#lnsgo"); pg.wait_for_selector("#lnsgo", state="detached", timeout=5000)
    pg.wait_for_function("(document.getElementById('conv').innerText.match(/everything was copied before/g)||[]).length>=2", timeout=15000); print("SENT twice-said")
    pg.goto("http://127.0.0.1:$PORT/?t=$TOK"); pg.wait_for_selector("[data-id='$LT']", timeout=8000); pg.click("[data-id='$LT']"); pg.wait_for_selector("#lndonebtn", timeout=8000); print("DONE", pg.inner_text("#lndonebtn")); b.close()
PY
python3 "$T/linspec.py" > "$T/linspec.txt" 2>&1
ok "the remote page: the spec's open items sent to a team (a sub-issue from Linear not sent back); Done offered only on a thread on an issue" "linlog 'not any(x[\"op\"]==\"create\" and \"ENG-50\" in x[\"title\"] for x in L)' && grep -q 'DONEBTN False' '$T/linspec.txt' && grep -q 'SENT twice-said' '$T/linspec.txt' && grep -q 'DONE Mark ENG-42 Done in Linear' '$T/linspec.txt'"
ok "Linear: forgotten" "api /api/linear '{\"key\":\"\"}' | grep -q '\"connected\":false' && [ ! -e '$T/data/linear.json' ]"
kill $LINPID 2>/dev/null
# --- project notes (roadmap 118): a helper proposes rules from the last exchange; one kept under "## Notes" ---
mkdir -p "$T/pn" && (cd "$T/pn" && git init -q && printf '# Rules\n\nUse tabs.\n' > AGENTS.md)
PN=$(api /api/new "{\"folder\":\"$T/pn\"}" | num id)
ok "project notes: nothing to learn from yet, said" "api /api/notes '{\"id\":$PN}' | grep -q 'Nothing to learn from yet'"
api /api/send "{\"id\":$PN,\"text\":\"fix the port check please\"}" >/dev/null; sleep 1; wait_idle $PN >/dev/null
api /api/notes "{\"id\":$PN}" > "$T/pn.json"
for i in $(seq 1 40); do api "/api/notes?id=$PN" | grep -q '"state":"done"' && break; sleep 0.3; done
ok "project notes: the helper asked as the desktop asks: AGENTS.md as it is, the request, the reply" "grep -q working '$T/pn.json' && INL 'propose at most three NEW rules' '\"Use tabs.\" in L[-1] and \"fix the port check please\" in L[-1] and \"The agent\x27s reply:\" in L[-1]'"
ok "project notes: the rules it proposed" "api '/api/notes?id=$PN' | python3 -c \"import json,sys; sys.exit(0 if json.load(sys.stdin)['rules']==['Run npm run lint before committing.','The port is set in src/app.js.'] else 1)\""
ok "project notes: what isn't one rule, refused" "api /api/notes/keep '{\"id\":$PN,\"rule\":\"\"}' | grep -q 'one line' && api /api/notes/keep '{\"id\":$PN,\"rule\":\"a\\nb\"}' | grep -q 'one line'"
api /api/notes/keep "{\"id\":$PN,\"rule\":\" - Run npm run lint before committing. \"}" >/dev/null
ok "project notes: one kept under Notes in AGENTS.md, said" "[ \"\$(cat '$T/pn/AGENTS.md')\" = \"\$(printf '# Rules\n\nUse tabs.\n\n## Notes\n\n- Run npm run lint before committing.')\" ] && said $PN 'Remembered for this project (AGENTS.md): Run npm run lint before committing.'"
mkdir -p "$T/pn2" && (cd "$T/pn2" && git init -q && printf '# Claude\n' > CLAUDE.md)
PN2=$(api /api/new "{\"folder\":\"$T/pn2\"}" | num id)
api /api/notes/keep "{\"id\":$PN2,\"rule\":\"Use pnpm.\"}" >/dev/null
ok "project notes: where CLAUDE.md is the one there, into it" "grep -q -- '- Use pnpm.' '$T/pn2/CLAUDE.md' && [ ! -e '$T/pn2/AGENTS.md' ]"
cat > "$T/pnpage.py" <<PY
from playwright.sync_api import sync_playwright
with sync_playwright() as p:
    b = p.chromium.launch(); pg = b.new_page(viewport={"width": 420, "height": 900})
    pg.goto("http://127.0.0.1:$PORT/?t=$TOK"); pg.wait_for_selector("[data-id='$PN']", timeout=8000); pg.click("[data-id='$PN']"); pg.wait_for_selector("#notesbtn", timeout=8000)
    pg.click("#notesbtn"); pg.wait_for_selector("[data-notekeep]", timeout=15000)
    print("RULES", " | ".join(pg.input_value("#note%d" % i) for i in range(len(pg.query_selector_all("[data-notekeep]")))))
    pg.fill("#note1", "The port is set in src/app.js, and checked in src/port.js."); pg.click("[data-notekeep='1']"); pg.wait_for_timeout(1000)
    print("KEPT", pg.inner_text("[data-notekeep='1']")); b.close()
PY
python3 "$T/pnpage.py" > "$T/pnpage.txt" 2>&1
ok "the remote page: Project notes: the rules, one edited and kept" "grep -q 'RULES Run npm run lint before committing. | The port is set in src/app.js.' '$T/pnpage.txt' && grep -q 'KEPT Kept' '$T/pnpage.txt' && grep -q -- '- The port is set in src/app.js, and checked in src/port.js.' '$T/pn/AGENTS.md'"
# --- a thread saved as a prompt (roadmap 120): your messages as the steps under {{task}}; offered after "/" ---
mkdir -p "$T/sp" && (cd "$T/sp" && git init -q)
SP2=$(api /api/new "{\"folder\":\"$T/sp\"}" | num id)
ok "saved as a prompt: nothing to save with no messages of yours" "api /api/prompts/save '{\"id\":$SP2,\"name\":\"x\"}' | grep -q 'no messages of yours'"
api /api/send "{\"id\":$SP2,\"text\":\"find the flaky test\"}" >/dev/null; sleep 1; wait_idle $SP2 >/dev/null
api /api/send "{\"id\":$SP2,\"text\":\"then fix it\nand say why\"}" >/dev/null; sleep 1; wait_idle $SP2 >/dev/null
ok "saved as a prompt: named, at the end of prompts.md, the desktop's steps; said" "api /api/prompts/save '{\"id\":$SP2,\"name\":\"Flaky test\"}' | grep -q '\"name\":\"Flaky test\"' && python3 -c \"import sys; s=open('$T/data/prompts.md').read(); sys.exit(0 if s.endswith('\n## Flaky test\n{{task}}\n\nWork through it the way an earlier thread did (\\\"find the flaky test\\\"):\n1. find the flaky test\n2. then fix it and say why\n') else 1)\" && said $SP2 'Saved as the prompt'"
ok "saved as a prompt: a name not taken; offered after / with the rest" "api /api/prompts/save '{\"id\":$SP2,\"name\":\"flaky test\"}' | grep -q '\"name\":\"flaky test (2)\"' && api \"/api/commands?id=$SP2\" | grep -q '\"name\":\"Flaky test\"'"
cat > "$T/sppage.py" <<PY
from playwright.sync_api import sync_playwright
with sync_playwright() as p:
    b = p.chromium.launch(); pg = b.new_page(viewport={"width": 420, "height": 900})
    pg.goto("http://127.0.0.1:$PORT/?t=$TOK"); pg.wait_for_selector("[data-id='$SP2']", timeout=8000); pg.click("[data-id='$SP2']"); pg.wait_for_selector("#spsavebtn", timeout=8000)
    pg.click("#spsavebtn"); print("NAME", pg.input_value("#spname")); pg.fill("#spname", "From the page"); pg.click("#spsave"); pg.wait_for_function("document.getElementById('spsaid').textContent.length>0", timeout=8000)
    print("SAID", pg.inner_text("#spsaid")); b.close()
PY
python3 "$T/sppage.py" > "$T/sppage.txt" 2>&1
ok "the remote page: Save as a prompt, named there" "grep -q 'NAME find the flaky test' '$T/sppage.txt' && grep -q 'SAID Saved as “From the page”.' '$T/sppage.txt' && grep -q '^## From the page$' '$T/data/prompts.md'"
# --- bookmarks (roadmap 121): a reply marked, listed by its first line, shown whole, taken off; kept ---
mkdir -p "$T/bm" && (cd "$T/bm" && git init -q)
BM=$(api /api/new "{\"folder\":\"$T/bm\"}" | num id)
ok "bookmarks: no reply yet, said" "api /api/bookmark '{\"id\":$BM,\"last\":true}' | grep -q 'No reply to bookmark yet'"
api /api/send "{\"id\":$BM,\"text\":\"where is the port set\"}" >/dev/null; sleep 1; wait_idle $BM >/dev/null
bmj() { api "/api/thread?id=$BM" | python3 -c "import json,sys; j=json.load(sys.stdin); print(eval(sys.argv[1]))" "$1"; }
ok "bookmarks: the last reply marked; listed by its first line" "api /api/bookmark '{\"id\":$BM,\"last\":true}' | grep -q '\"marked\":true' && [ \"\$(bmj 'len(j[\"bookmarks\"])')\" = 1 ] && bmj 'j[\"bookmarks\"][0][\"text\"]' | grep -q 'The port is set in'"
BE=$(bmj 'j["bookmarks"][0]["entry"]')
ok "bookmarks: one shown whole; what isn't an entry, refused" "api \"/api/bookmark?id=$BM&entry=$BE\" | grep -q 'const port = process.env.PORT' && api \"/api/bookmark?id=$BM&entry=999\" | grep -q 'no such entry' && api /api/bookmark '{\"id\":$BM}' | grep -q 'Which message'"
kill -TERM $SPID; wait $SPID 2>/dev/null; start
BM=$(api /api/threads | python3 -c "import json,sys; print([x['id'] for x in json.load(sys.stdin) if x['folder']=='$T/bm'][0])")   # (ids aren't kept across a restart: found by its folder)
ok "bookmarks: kept after a restart" "[ \"\$(bmj 'j[\"bookmarks\"][0][\"entry\"]')\" = $BE ]"
ok "bookmarks: taken off" "api /api/bookmark '{\"id\":$BM,\"entry\":$BE}' | grep -q '\"marked\":false' && [ \"\$(bmj 'j.get(\"bookmarks\")')\" = None ]"
cat > "$T/bmpage.py" <<PY
from playwright.sync_api import sync_playwright
with sync_playwright() as p:
    b = p.chromium.launch(); pg = b.new_page(viewport={"width": 420, "height": 900})
    pg.goto("http://127.0.0.1:$PORT/?t=$TOK"); pg.wait_for_selector("[data-id='$BM']", timeout=8000); pg.click("[data-id='$BM']"); pg.wait_for_selector("#bmlast", timeout=8000)
    pg.click("#bmlast"); pg.wait_for_selector("#bmx", timeout=5000); print("MARK", pg.inner_text("#ctxbox [role=status]"))
    pg.click("#bmlist"); pg.wait_for_selector("[data-bm]", timeout=5000); print("LIST", pg.inner_text("[data-bm]"))
    pg.click("[data-bm]"); pg.wait_for_selector("#bmoff", timeout=5000); print("WHOLE", "process.env.PORT" in pg.inner_text("#ctxbox"))
    pg.click("#bmoff"); pg.wait_for_timeout(800); print("AFTER", pg.inner_text("#ctxbox").replace("\n", " | ")); b.close()
PY
python3 "$T/bmpage.py" > "$T/bmpage.txt" 2>&1
ok "the remote page: the last reply bookmarked; Bookmarks; one shown whole; taken off" "grep -q 'MARK Bookmarked' '$T/bmpage.txt' && grep -q 'LIST The port is set in' '$T/bmpage.txt' && grep -q 'WHOLE True' '$T/bmpage.txt' && grep -q 'AFTER Bookmarks | .*None here yet' '$T/bmpage.txt'"
# --- while you were away (roadmap 123): what finished since a time, as the desktop says it; since you last looked; kept after a restart ---
sleep 1; AW0=$(date +%s); sleep 1
mkdir -p "$T/aw" && (cd "$T/aw" && git init -q)
AW=$(api /api/new "{\"folder\":\"$T/aw\"}" | num id)
api /api/send "{\"id\":$AW,\"text\":\"check the port\"}" >/dev/null; sleep 1; wait_idle $AW >/dev/null
for i in $(seq 1 30); do said $AW 'files changed' && break; sleep 0.3; done; sleep 1   # (what it changed is said just after the turn; and a second later: what happens in the second you look is shown again, not lost)
AWT=$(api "/api/thread?id=$AW" | num title)
awj() { python3 -c "import json,sys; j=json.load(sys.stdin); sys.exit(0 if eval(sys.argv[1]) else 1)" "$1"; }
cat > "$T/awpage.py" <<PY
from playwright.sync_api import sync_playwright
with sync_playwright() as p:
    b = p.chromium.launch(); pg = b.new_page(viewport={"width": 420, "height": 900})
    pg.goto("http://127.0.0.1:$PORT/?t=$TOK"); pg.wait_for_selector("#awcard", timeout=8000); print("CARD", pg.inner_text("#awcard").replace("\n", " | "))
    pg.click("#awx"); pg.wait_for_timeout(800); print("GONE", pg.query_selector("#awcard") is None)
    pg.reload(); pg.wait_for_selector(".t", timeout=8000); pg.wait_for_timeout(1500); print("AGAIN", pg.query_selector("#awcard") is None)
    pg.click("#aw"); pg.wait_for_selector("#awcard", timeout=5000); print("ASKED", pg.inner_text("#awcard").replace("\n", " | ")); b.close()
PY
python3 "$T/awpage.py" > "$T/awpage.txt" 2>&1
ok "the remote page: while you were away, a card as it opens (the last eight hours, the first time); Got it; not again; Away shows it again" "grep -q 'CARD While you were away (480 min) | .*Done (' '$T/awpage.txt' && grep -q 'GONE True' '$T/awpage.txt' && grep -q 'AGAIN True' '$T/awpage.txt' && grep -q 'ASKED While you were away (480 min).*$AWT (Claude): 1 turn' '$T/awpage.txt'"
ok "away: since a time: what finished, by thread, as the desktop says it" "api \"/api/away?since=$AW0\" | awj 'j[\"finished\"]==1 and \"## Done (1)\" in j[\"markdown\"] and \"- **$AWT** (Claude): 1 turn\" in j[\"markdown\"] and not j[\"nothing\"]'"
ok "away: since you last looked (the card's Got it), so nothing; said so" "api '/api/away?peek=1' | awj 'j[\"nothing\"] and j[\"minutes\"]<5 and j[\"markdown\"]==\"Nothing happened while you were away.\"'"
kill -TERM $SPID; wait $SPID 2>/dev/null; start
AW=$(api /api/threads | python3 -c "import json,sys; print([x['id'] for x in json.load(sys.stdin) if x['folder']=='$T/aw'][0])")
ok "away: after a restart, what happened keeps its time; never looked since the restart: the last eight hours" "api \"/api/away?since=$AW0\" | awj '\"- **$AWT** (Claude): 1 turn\" in j[\"markdown\"]' && api '/api/away?peek=1' | awj 'j[\"minutes\"]==480 and \"$AWT\" in j[\"markdown\"]' && api \"/api/away?since=\$(date +%s)\" | awj 'j[\"nothing\"]'"
# --- search inside conversations (roadmap 124): the threads that say it, how often, a snippet; the page opens one there ---
mkdir -p "$T/sr" && (cd "$T/sr" && git init -q)
SR=$(api /api/new "{\"folder\":\"$T/sr\"}" | num id)
api /api/send "{\"id\":$SR,\"text\":\"where is the zebra-quokka setting read? the Zebra-Quokka one\"}" >/dev/null; sleep 1; wait_idle $SR >/dev/null
srj() { python3 -c "import json,sys; j=json.load(sys.stdin); sys.exit(0 if eval(sys.argv[1]) else 1)" "$1"; }
ok "search: the threads that say it, case folded; how often; a snippet around the first; its entry" "api '/api/search?q=ZEBRA-QUOKKA' | srj '[x[\"id\"] for x in j[\"threads\"]]==[$SR] and j[\"threads\"][0][\"hits\"]==2 and j[\"threads\"][0][\"snippet\"].startswith(\"where is the zebra-quokka setting\") and j[\"threads\"][0][\"entry\"]==0'"
ok "search: newest first; none: an empty list; under three characters: refused" "api '/api/search?q=the%20port%20is%20set' | srj 'len(j[\"threads\"])>=1 and j[\"threads\"][0][\"id\"]==$SR' && api '/api/search?q=no-such-words-anywhere' | srj 'j[\"threads\"]==[]' && api '/api/search?q=ze' | grep -q 'Three or more characters'"
cat > "$T/srpage.py" <<PY
from playwright.sync_api import sync_playwright
with sync_playwright() as p:
    b = p.chromium.launch(); pg = b.new_page(viewport={"width": 420, "height": 900})
    pg.goto("http://127.0.0.1:$PORT/?t=$TOK"); pg.wait_for_selector("#srch", timeout=8000)
    if pg.query_selector("#awx"): pg.click("#awx")
    pg.fill("#srch", "zebra-q"); pg.wait_for_selector("[data-sid]", timeout=8000)
    print("FOUND", pg.inner_text("#srchres").replace("\n", " | ")); print("LISTED", len([d for d in pg.query_selector_all("#list .t") if d.is_visible()]))
    pg.click("[data-sid='$SR']"); pg.wait_for_selector("#srchmark", timeout=8000); print("MARKED", pg.inner_text("#srchmark")); b.close()
PY
python3 "$T/srpage.py" > "$T/srpage.txt" 2>&1
ok "the remote page: searched; said in which conversation, how often, the snippet; the list kept to the titles that say it; opened there, the words marked" "grep -q 'FOUND Said in 1 conversation: | .* | Claude · 2 times | where is the zebra-quokka setting read' '$T/srpage.txt' && grep -q 'LISTED 1' '$T/srpage.txt' && grep -q 'MARKED zebra-q' '$T/srpage.txt'"
# --- the changes across projects (roadmap 125): each folder with work not committed, by its latest thread; the page opens one ---
mkdir -p "$T/ova" "$T/ovb"
(cd "$T/ova" && git init -q -b main && printf 'a\nb\n' > app.js && printf '# Spec\n\n- [x] One\n- [ ] Two\n' > SPEC.md && git add . && git -c user.email=t@t -c user.name=t commit -qm one && printf 'a\nB\nc\n' > app.js && echo new > new.txt)
(cd "$T/ovb" && git init -q -b main && echo x > x.txt && git add . && git -c user.email=t@t -c user.name=t commit -qm one)
OVA=$(api /api/new "{\"folder\":\"$T/ova\"}" | num id); OVB=$(api /api/new "{\"folder\":\"$T/ovb\"}" | num id)
api /api/send "{\"id\":$OVA,\"text\":\"tidy app.js\"}" >/dev/null; sleep 1; wait_idle $OVA >/dev/null
for i in $(seq 1 40); do api '/api/overview?refresh=1' >/dev/null; break; done
for i in $(seq 1 40); do api /api/overview | grep -q '"scanning":false' && break; sleep 0.3; done
ovj() { api /api/overview | python3 -c "import json,sys; j=json.load(sys.stdin); R=[x for x in j['rows'] if x['folder']==sys.argv[2]]; sys.exit(0 if eval(sys.argv[1]) else 1)" "$1" "$2"; }
ok "changes across projects: a folder with work not committed: its thread, branch, files (one not tracked yet), lines, the spec" "ovj 'len(R)==1 and R[0][\"thread\"]==$OVA and R[0][\"branch\"]==\"main\" and R[0][\"files\"]>=2 and R[0][\"added\"]>=1 and R[0][\"removed\"]>=1 and R[0][\"spec_done\"]==1 and R[0][\"spec_total\"]==2 and not R[0][\"busy\"]' '$T/ova'"
ok "changes across projects: a folder with everything committed: not listed" "ovj 'R==[]' '$T/ovb'"
cat > "$T/ovpage.py" <<PY
from playwright.sync_api import sync_playwright
with sync_playwright() as p:
    b = p.chromium.launch(); pg = b.new_page(viewport={"width": 420, "height": 900})
    pg.goto("http://127.0.0.1:$PORT/?t=$TOK"); pg.wait_for_selector("#ov:not(.hide)", timeout=8000)
    if pg.query_selector("#awx"): pg.click("#awx")
    pg.click("#ov"); pg.wait_for_selector("[data-ovt='$OVA']", timeout=15000)
    print("ROW", pg.inner_text("[data-ovt='$OVA']").replace("\n", " | ")); print("SAID", pg.inner_text("#ovsaid"))
    pg.click("[data-ovt='$OVA']"); pg.wait_for_selector("#box", state="visible", timeout=8000); pg.wait_for_timeout(1500); print("OPENED", pg.inner_text("#title")); b.close()
PY
python3 "$T/ovpage.py" > "$T/ovpage.txt" 2>&1
ok "the remote page: Changes: each folder's row (branch, files and lines, the spec); one opens its thread" "grep -q 'ROW tidy app.js | main · [0-9]* files, +[0-9]* −[0-9]* · spec 1 of 2 | $T/ova' '$T/ovpage.txt' && grep -q 'SAID [0-9]* folders\\? with changes not committed yet' '$T/ovpage.txt' && grep -q 'OPENED tidy app.js' '$T/ovpage.txt'"
# --- a thread exported to Markdown (roadmap 126): the whole conversation, in the desktop's shape; the page downloads it ---
mkdir -p "$T/ex" && (cd "$T/ex" && git init -q)
EX=$(api /api/new "{\"folder\":\"$T/ex\"}" | num id)
api /api/send "{\"id\":$EX,\"text\":\"explain: the port/host?\"}" >/dev/null; sleep 1; wait_idle $EX >/dev/null
api "/api/export?id=$EX" > "$T/ex.json"
exj() { python3 -c "import json,sys; j=json.load(open(sys.argv[2])); m=j['markdown']; sys.exit(0 if eval(sys.argv[1]) else 1)" "$1" "$2"; }
ok "export: the file named from the title (what a file name can't hold, replaced); the header as the desktop's" "exj 'j[\"file\"]==\"explain_ the port_host_.md\" and m.startswith(\"# explain: the port/host?\\n\\n*Claude · $T/ex · exported 20\")' '$T/ex.json'"
ok "export: your message under You and when; the agent's reply under its name; its steps; what c3code said" "exj '\"### You · 20\" in m and \"\\nexplain: the port/host?\\n\" in m and \"### Claude\\n\\n\" in m and \"The port is set\" in m and \"- **\" in m and \"*Done in \" in m and m.index(\"### You\")<m.index(\"### Claude\")' '$T/ex.json'"
ok "export: no such thread: refused" "api '/api/export?id=99999' | grep -q 'no such thread'"
cat > "$T/expage.py" <<PY
from playwright.sync_api import sync_playwright
with sync_playwright() as p:
    b = p.chromium.launch(); pg = b.new_page(viewport={"width": 420, "height": 900}, accept_downloads=True)
    pg.goto("http://127.0.0.1:$PORT/?t=$TOK"); pg.wait_for_selector("[data-id='$EX']", timeout=8000); pg.click("[data-id='$EX']"); pg.wait_for_selector("#exportbtn", timeout=8000)
    with pg.expect_download(timeout=8000) as d: pg.click("#exportbtn")
    dl = d.value; path = dl.path(); print("NAME", dl.suggested_filename); print("FIRST", open(path, encoding="utf-8").read().split("\n")[0]); b.close()
PY
python3 "$T/expage.py" > "$T/expage.txt" 2>&1
ok "the remote page: Download as Markdown: the file, named from the title, the conversation in it" "grep -q 'NAME explain_ the port_host_.md' '$T/expage.txt' && grep -q 'FIRST # explain: the port/host?' '$T/expage.txt'"
# --- a message that waits for another thread (roadmap 127): queued; sent when that turn ends well; cancelled, its text back; kept across a restart ---
mkdir -p "$T/af1" "$T/af2" && (cd "$T/af1" && git init -q) && (cd "$T/af2" && git init -q)
AFA=$(api /api/new "{\"folder\":\"$T/af1\"}" | num id); AFB=$(api /api/new "{\"folder\":\"$T/af2\"}" | num id)
api /api/send "{\"id\":$AFA,\"text\":\"build the api\"}" >/dev/null; sleep 1; wait_idle $AFA >/dev/null
afj() { api "/api/thread?id=$1" | python3 -c "import json,sys; j=json.load(sys.stdin); a=j.get('after'); sys.exit(0 if eval(sys.argv[1]) else 1)" "$2"; }
ok "after: refused for the thread itself, with nothing to send, or no such thread" "api /api/after '{\"id\":$AFB,\"after\":$AFB,\"text\":\"x\"}' | grep -q 'Which thread to wait for' && api /api/after '{\"id\":$AFB,\"after\":$AFA,\"text\":\"\"}' | grep -q 'Nothing to send' && api /api/after '{\"id\":$AFB,\"after\":99999,\"text\":\"x\"}' | grep -q 'Which thread to wait for'"
api /api/after "{\"id\":$AFB,\"after\":$AFA,\"text\":\"write the docs for it\"}" >/dev/null
ok "after: queued, said; the thread says what waits and for which thread; a second refused" "said $AFB 'Queued: it goes when' && afj $AFB 'a and a[\"thread\"]==$AFA and a[\"title\"]==\"build the api\" and a[\"text\"]==\"write the docs for it\" and not a.get(\"go\")' && api /api/after '{\"id\":$AFB,\"after\":$AFA,\"text\":\"y\"}' | grep -q 'waiting here already'"
api /api/send "{\"id\":$AFA,\"text\":\"and its tests\"}" >/dev/null; sleep 1; wait_idle $AFA >/dev/null
for i in $(seq 1 40); do said $AFB 'so the queued message went' && break; sleep 0.3; done; sleep 1; wait_idle $AFB >/dev/null
ok "after: that thread's turn ended well: it went, said; this thread's turn ran on it" "said $AFB 'build the api\\\\\" finished its turn, so the queued message went.' && api \"/api/thread?id=$AFB\" | python3 -c \"import json,sys; t=json.load(sys.stdin); sys.exit(0 if 'after' not in t and 'write the docs for it' in t['markdown'] and 'The port is set' in t['markdown'] else 1)\""
api /api/after "{\"id\":$AFB,\"after\":$AFA,\"text\":\"and the changelog\"}" >/dev/null
kill -TERM $SPID; wait $SPID 2>/dev/null; start
AFA=$(api /api/threads | python3 -c "import json,sys; print([x['id'] for x in json.load(sys.stdin) if x['folder']=='$T/af1'][0])"); AFB=$(api /api/threads | python3 -c "import json,sys; print([x['id'] for x in json.load(sys.stdin) if x['folder']=='$T/af2'][0])")
ok "after: kept across a restart, still waiting for the same thread" "afj $AFB 'a and a[\"thread\"]==$AFA and a[\"text\"]==\"and the changelog\"'"
ok "after: cancelled: its text back; nothing waits; said" "api /api/after '{\"id\":$AFB,\"cancel\":true}' | grep -q '\"text\":\"and the changelog\"' && afj $AFB 'a is None' && said $AFB 'The queued message was cancelled.' && api /api/after '{\"id\":$AFB,\"cancel\":true}' | grep -q 'Nothing is waiting here'"
cat > "$T/afpage.py" <<PY
from playwright.sync_api import sync_playwright
with sync_playwright() as p:
    b = p.chromium.launch(); pg = b.new_page(viewport={"width": 420, "height": 900})
    pg.goto("http://127.0.0.1:$PORT/?t=$TOK"); pg.wait_for_selector("[data-id='$AFB']", timeout=8000); pg.click("[data-id='$AFB']"); pg.wait_for_selector("#afterbtn", timeout=8000)
    pg.fill("#box", "update the readme"); pg.click("#afterbtn"); pg.wait_for_selector("[data-aft='$AFA']", timeout=5000); pg.click("[data-aft='$AFA']")
    pg.wait_for_selector("#afcancel", timeout=8000); print("WAIT", pg.inner_text("#afwait").replace("\n", " | ")); print("BOX", repr(pg.input_value("#box")))
    pg.click("#afcancel"); pg.wait_for_timeout(2500); print("BACK", repr(pg.input_value("#box"))); print("GONE", pg.query_selector("#afcancel") is None); b.close()
PY
python3 "$T/afpage.py" > "$T/afpage.txt" 2>&1
grep -q 'GONE True' "$T/afpage.txt" || tail -4 "$T/afpage.txt" | sed 's/^/    | /'   # (what the page said, if it went wrong)
ok "the remote page: sent after another thread: picked, the box emptied, what waits shown; cancelled: its text back" "grep -q 'WAIT Waiting for “build the api” to finish its turn: update the readme' '$T/afpage.txt' && grep -q \"BOX ''\" '$T/afpage.txt' && grep -q \"BACK 'update the readme'\" '$T/afpage.txt' && grep -q 'GONE True' '$T/afpage.txt'"
# --- resend with another model (roadmap 128): your last message again, that model for that turn only, then back ---
mkdir -p "$T/rs" "$T/rs2" && (cd "$T/rs" && git init -q) && (cd "$T/rs2" && git init -q)
RS=$(api /api/new "{\"folder\":\"$T/rs\"}" | num id); RS2=$(api /api/new "{\"folder\":\"$T/rs2\"}" | num id)
api /api/send "{\"id\":$RS,\"text\":\"which port does it use\"}" >/dev/null; sleep 1; wait_idle $RS >/dev/null
ok "resend: refused without a model, or with no message of yours yet" "api /api/resend '{\"id\":$RS}' | grep -q 'Which model' && api /api/resend '{\"id\":$RS2,\"model\":\"sonnet\"}' | grep -q 'no message of yours'"
api /api/resend "{\"id\":$RS,\"model\":\"sonnet\"}" >/dev/null
for i in $(seq 1 60); do said $RS 'for your next message' && break; sleep 0.3; done
ok "resend: said; that model asked for; your last message again; then back to the thread's own, said" "said $RS 'Your last message again, with sonnet for this turn only.' && grep -q '\"subtype\":\"set_model\",\"model\":\"sonnet\"' '$T/in.log' && INL 'which port does it use' 'len(L)>=2' && said $RS 'Back to the agent.s own default model for your next message.' && api \"/api/thread?id=$RS\" | python3 -c \"import json,sys; sys.exit(0 if json.load(sys.stdin).get('model','')=='' else 1)\""
cat > "$T/rspage.py" <<PY
from playwright.sync_api import sync_playwright
with sync_playwright() as p:
    b = p.chromium.launch(); pg = b.new_page(viewport={"width": 420, "height": 900})
    pg.goto("http://127.0.0.1:$PORT/?t=$TOK"); pg.wait_for_selector("[data-id='$RS']", timeout=8000); pg.click("[data-id='$RS']"); pg.wait_for_selector("#resendbtn", timeout=8000)
    pg.click("#resendbtn"); pg.wait_for_selector("#rsx", timeout=5000); print("ASKED", pg.inner_text("#ctxbox").split("\n")[0])
    if pg.query_selector("[data-rsm]"): pg.click("[data-rsm]")
    else: pg.fill("#rsmodel", "haiku"); pg.click("#rsgo")
    pg.wait_for_function("(document.getElementById('conv').innerText.match(/for your next message/g)||[]).length>=2", timeout=20000); print("BACK twice"); b.close()
PY
python3 "$T/rspage.py" > "$T/rspage.txt" 2>&1
ok "the remote page: Resend my last message with…: the model picked; sent; back after" "grep -q 'ASKED Send your last message again with which model? This turn only' '$T/rspage.txt' && grep -q 'BACK twice' '$T/rspage.txt'"
# --- the agent doctor (roadmap 129): each agent it's set up with (the stand-ins), the ones it can't find, git, gh, its data folder ---
api /api/doctor '{}' >/dev/null
for i in $(seq 1 150); do api /api/doctor | grep -q '"running":false' && break; sleep 0.4; done
api /api/doctor > "$T/doctor.json"
dcj() { python3 -c "import json,sys; m=json.load(open(sys.argv[2])).get('markdown',''); sys.exit(0 if eval(sys.argv[1]) else 1)" "$1" "$2"; }
ok "agent doctor: Claude Code found, its version; no handshake (it costs tokens)" "dcj '\"### Claude Code\" in m and \"fake_claude_native\" in m.split(\"### Codex\")[0] and \"Handshake: not tried\" in m' '$T/doctor.json'"
ok "agent doctor: Codex's app-server answers, and the sign-in said; an ACP agent's session opened" "dcj '\"the app-server answers\" in m.split(\"### Grok\")[0] and \"- Sign-in:\" in m.split(\"### Grok\")[0] and \"**ready**: it answers and you\\x27re signed in\" in m.split(\"### Grok\")[1].split(\"### OpenCode\")[0]' '$T/doctor.json'"
ok "agent doctor: one it can't find said, and where to give it; git, gh and the data folder; kept as doctor.md" "dcj '\"**Not found.** c3code-server looks for\" in m and \"### Tools\" in m and \"- git:\" in m and \"Data folder:\" in m and \"(writable)\" in m' '$T/doctor.json' && grep -q '^# Agent doctor' '$T/data/doctor.md'"
cat > "$T/drpage.py" <<PY
from playwright.sync_api import sync_playwright
with sync_playwright() as p:
    b = p.chromium.launch(); pg = b.new_page(viewport={"width": 420, "height": 900})
    pg.goto("http://127.0.0.1:$PORT/?t=$TOK"); pg.wait_for_selector("#dr:not(.hide)", timeout=8000); pg.click("#dr")
    pg.wait_for_function("(document.getElementById('drsaid')||{}).textContent&&document.getElementById('drsaid').textContent.startsWith('Done')", timeout=60000)
    t = pg.inner_text("#conv"); print("SAID", pg.inner_text("#drsaid")); print("HAS", all(x in t for x in ("Claude Code", "Codex", "the app-server answers", "Tools"))); b.close()
PY
python3 "$T/drpage.py" > "$T/drpage.txt" 2>&1
ok "the remote page: Agent doctor: run, the report shown as it comes back, where it's kept" "grep -q 'SAID Done: kept as doctor.md' '$T/drpage.txt' && grep -q 'HAS True' '$T/drpage.txt'"
# --- spending on the remote page (roadmap 130): the rows of the desktop's CSV; bars by day and agent, totals, by project, the CSV ---
mkdir -p "$T/spx" && (cd "$T/spx" && git init -q)
SPX=$(api /api/new "{\"folder\":\"$T/spx\"}" | num id)
api /api/send "{\"id\":$SPX,\"text\":\"what does it cost\"}" >/dev/null; sleep 1; wait_idle $SPX >/dev/null
ok "spending: each day, agent and project with its cost and tokens (the CSV's rows), adding up to the total" "api /api/spending | python3 -c \"import json,sys; j=json.load(sys.stdin); R=j['rows']; sys.exit(0 if R and any(x['project'] in ('spx', '(other projects)') and x['agent']=='Claude' and x['cost']>0 and x['tokens']>0 for x in R) and abs(sum(x['cost'] for x in R)-j['total'])<1e-6 and len(j['projects'])<=64 else 1)\""
cat > "$T/sppage.py" <<PY
from playwright.sync_api import sync_playwright
with sync_playwright() as p:
    b = p.chromium.launch(); pg = b.new_page(viewport={"width": 420, "height": 900}, accept_downloads=True)
    pg.goto("http://127.0.0.1:$PORT/?t=$TOK"); pg.wait_for_selector("#sp:not(.hide)", timeout=8000); pg.click("#sp"); pg.wait_for_selector("#spchart", timeout=8000)
    print("BARS", len(pg.query_selector_all("#spchart .spd"))); print("LAST", pg.query_selector_all("#spchart .spd")[-1].get_attribute("aria-label"))
    print("LEGEND", pg.inner_text("#splegend").replace("\n", " | ")); print("PROJ", len(pg.query_selector_all("#spproj tr")) > 0)
    pg.query_selector_all("#spchart .spd")[-1].focus(); print("TIP", pg.inner_text("#sptip"))
    with pg.expect_download(timeout=8000) as d: pg.click("#spcsv")
    t = open(d.value.path(), encoding="utf-8").read().split("\n"); print("CSV", t[0]); print("ROW", any(",Claude,\"" in x for x in t[1:])); b.close()
PY
python3 "$T/sppage.py" > "$T/sppage.txt" 2>&1
ok "the remote page: Spending: 30 days of bars (each said: its day and amounts), each agent's total, by project; the desktop's CSV" "grep -q 'BARS 30' '$T/sppage.txt' && grep -q 'LAST [0-9-]*: Claude \\\$' '$T/sppage.txt' && grep -q 'LEGEND Claude: \\\$' '$T/sppage.txt' && grep -q 'PROJ True' '$T/sppage.txt' && grep -q 'TIP [0-9-]*: Claude' '$T/sppage.txt' && grep -q 'CSV date,agent,project,cost_usd,tokens' '$T/sppage.txt' && grep -q 'ROW True' '$T/sppage.txt'"
# --- cross-agent review (roadmap 131): another agent reviews the last turn, read-only, with the task and the diff; its feedback sent back ---
mkdir -p "$T/xr" && (cd "$T/xr" && git init -q -b main && echo a > a.txt && git add . && git -c user.email=t@t -c user.name=t commit -qm one)
XR=$(api /api/new "{\"folder\":\"$T/xr\"}" | num id); XR2=$(api /api/new "{\"folder\":\"$T/xr\"}" | num id)
api /api/send "{\"id\":$XR,\"text\":\"make the port configurable\"}" >/dev/null; sleep 1; wait_idle $XR >/dev/null
ok "cross review: refused for an agent it doesn't know, a thread with no turn yet, or one that isn't a review" "api /api/crossreview '{\"id\":$XR,\"agent\":\"nope\"}' | grep -q 'Which agent reviews it' && api /api/crossreview '{\"id\":$XR2,\"agent\":\"codex\"}' | grep -q 'no turn of its to review' && api /api/crossreview/back '{\"id\":$XR}' | grep -q \"isn't a review\""
RV=$(api /api/crossreview "{\"id\":$XR,\"agent\":\"codex\"}" | python3 -c "import json,sys; print(json.load(sys.stdin).get('thread',0))")
sleep 1
for i in $(seq 1 60); do api "/api/thread?id=$RV" | grep -q '"approval"' && api /api/approve "{\"id\":$RV,\"choice\":2}" >/dev/null; api "/api/thread?id=$RV" | grep -q '"busy":false' && break; sleep 0.3; done   # (the stand-in Codex asks to run the tests, then to edit: declined)
ok "cross review: a read-only Codex thread, named for it, on whose it is; sent the task and the turn's diff in the desktop's words; said in the thread" "api \"/api/thread?id=$RV\" | python3 -c \"import json,sys; t=json.load(sys.stdin); m=t['markdown']; sys.exit(0 if t['title']=='Review: make the port configurable' and t['review_of']['thread']==$XR and t.get('mode')=='read-only' and 'another coding agent (Claude) just made' in m and 'make the port configurable' in m and 'diff --git' in m else 1)\" && said $XR 'Codex reviews this turn.s changes, read-only'"
api /api/crossreview/back "{\"id\":$RV}" >/dev/null; sleep 1; wait_idle $XR >/dev/null
ok "cross review: sent back: the thread it reviewed gets the feedback, to fix" "INL 'Codex reviewed your last changes. Their feedback:' 'len(L)==1'"
ok "findings: a review is asked for them; prose leaves the thread with none" "api \"/api/thread?id=$RV\" | grep -q 'Reply with only this JSON' && api '/api/findings?id=$XR' | grep -q '\"findings\":\[\]'"
cat > "$T/xrpage.py" <<PY
from playwright.sync_api import sync_playwright
with sync_playwright() as p:
    b = p.chromium.launch(); pg = b.new_page(viewport={"width": 420, "height": 900})
    pg.goto("http://127.0.0.1:$PORT/?t=$TOK"); pg.wait_for_selector("[data-id='$XR']", timeout=8000); pg.click("[data-id='$XR']"); pg.wait_for_selector("#xrbtn", timeout=8000)
    pg.click("#xrbtn"); pg.wait_for_selector("[data-xra='claude']", timeout=5000); pg.click("[data-xra='claude']")
    pg.wait_for_function("document.getElementById('title').textContent.startsWith('Review:')", timeout=15000); print("OPENED", pg.inner_text("#title"))
    pg.wait_for_selector("#xrback", timeout=20000); print("BACK", pg.inner_text("#xrback")); b.close()
PY
python3 "$T/xrpage.py" > "$T/xrpage.txt" 2>&1
grep -q 'BACK' "$T/xrpage.txt" || tail -3 "$T/xrpage.txt" | sed 's/^/    | /'
ok "the remote page: Ask another agent to review the last turn: the agent picked; the review opened, with Send the review back" "grep -q 'OPENED Review: ' '$T/xrpage.txt' && grep -q 'BACK Send the review back' '$T/xrpage.txt'"
# --- project context (roadmap 132): AGENTS.md read, saved with CLAUDE.md importing it, CLAUDE.md's content moved in, drafted by an agent ---
mkdir -p "$T/pc/sub" "$T/pc2" && (cd "$T/pc" && git init -q) && (cd "$T/pc2" && git init -q && printf 'Use tabs.\n' > CLAUDE.md)
PC=$(api /api/new "{\"folder\":\"$T/pc/sub\"}" | num id); PC2=$(api /api/new "{\"folder\":\"$T/pc2\"}" | num id)
pcj() { python3 -c "import json,sys; j=json.load(sys.stdin); sys.exit(0 if eval(sys.argv[1]) else 1)" "$1"; }
ok "project context: the repository's AGENTS.md (not there yet), and CLAUDE.md's state" "api '/api/project_context?id=$PC' | pcj 'j[\"path\"]==\"$T/pc/AGENTS.md\" and not j[\"exists\"] and j[\"text\"]==\"\" and j[\"claude\"]==\"none\" and j[\"lines\"]==0'"
ok "project context: saved, CLAUDE.md importing it, its length said; said in the thread" "api /api/project_context '{\"id\":$PC,\"text\":\"# Notes\\n\\nRun make test.\\n\",\"import\":true}' | pcj 'j[\"exists\"] and j[\"lines\"]==3 and j[\"length\"].startswith(\"3 lines\") and j[\"claude\"]==\"imports\"' && [ \"\$(cat '$T/pc/CLAUDE.md')\" = '@AGENTS.md' ] && grep -q 'Run make test.' '$T/pc/AGENTS.md' && said $PC 'Saved the project.s AGENTS.md (CLAUDE.md imports it'"
ok "project context: CLAUDE.md's own content moved into AGENTS.md; CLAUDE.md imports it; refused once there's none" "api '/api/project_context?id=$PC2' | pcj 'j[\"claude\"]==\"own\"' && api /api/project_context '{\"id\":$PC2,\"move\":true}' | grep -q '\"ok\":true' && grep -qx 'Use tabs.' '$T/pc2/AGENTS.md' && [ \"\$(cat '$T/pc2/CLAUDE.md')\" = '@AGENTS.md' ] && api /api/project_context '{\"id\":$PC2,\"move\":true}' | grep -q 'nothing of its own to move'"
PCD=$(api /api/project_context "{\"id\":$PC,\"draft\":true}" | python3 -c "import json,sys; print(json.load(sys.stdin).get('thread',0))")
sleep 1; wait_idle $PCD >/dev/null
ok "project context: drafted by the thread's agent, in a thread of its own at the repository's top, asked in the desktop's words" "api \"/api/thread?id=$PCD\" | pcj 'j[\"title\"]==\"Draft AGENTS.md\" and j[\"folder\"]==\"$T/pc\"' && INL 'Write (or improve) AGENTS.md at the root of this repository' 'len(L)>=1'"
cat > "$T/pcpage.py" <<PY
from playwright.sync_api import sync_playwright
with sync_playwright() as p:
    b = p.chromium.launch(); pg = b.new_page(viewport={"width": 420, "height": 900})
    pg.goto("http://127.0.0.1:$PORT/?t=$TOK"); pg.wait_for_selector("[data-id='$PC']", timeout=8000); pg.click("[data-id='$PC']"); pg.wait_for_selector("#pcbtn", timeout=8000)
    pg.click("#pcbtn"); pg.wait_for_selector("#pctext", timeout=5000); print("TEXT", repr(pg.input_value("#pctext")))
    pg.fill("#pctext", "# Notes\n\nRun make test.\nUse make lint too.\n"); print("INFO", pg.inner_text("#pcinfo"))
    pg.click("#pcsave"); pg.wait_for_function("document.getElementById('pcsaid').textContent==='Saved.'", timeout=5000); print("SAVED"); b.close()
PY
python3 "$T/pcpage.py" > "$T/pcpage.txt" 2>&1
ok "the remote page: Project context: AGENTS.md in an editor, its length said as you type; saved" "grep -q \"TEXT '# Notes\\\\\\\\n\\\\\\\\nRun make test.\\\\\\\\n'\" '$T/pcpage.txt' && grep -q 'INFO 4 lines — short and focused: good.' '$T/pcpage.txt' && grep -q SAVED '$T/pcpage.txt' && grep -qx 'Use make lint too.' '$T/pc/AGENTS.md'"
# --- your past messages, a thread like this one, a walk-through (roadmap 133) ---
mkdir -p "$T/hs" "$T/hs2" && (cd "$T/hs" && git init -q) && (cd "$T/hs2" && git init -q)
HS=$(api /api/new "{\"folder\":\"$T/hs\",\"mode\":\"plan\"}" | num id); HS2=$(api /api/new "{\"folder\":\"$T/hs2\"}" | num id)
api /api/send "{\"id\":$HS,\"text\":\"first okapi question\"}" >/dev/null; sleep 1; wait_idle $HS >/dev/null; sleep 1
api /api/send "{\"id\":$HS2,\"text\":\"second okapi question\"}" >/dev/null; sleep 1; wait_idle $HS2 >/dev/null; sleep 1
api /api/send "{\"id\":$HS2,\"text\":\"first okapi question\"}" >/dev/null; sleep 1; wait_idle $HS2 >/dev/null
hsj() { python3 -c "import json,sys; M=json.load(sys.stdin)['messages']; sys.exit(0 if eval(sys.argv[1]) else 1)" "$1"; }
ok "past messages: yours in every thread, newest first, each once; found by words (case folded), with the thread" "api '/api/history?q=OKAPI' | hsj '[m[\"text\"] for m in M]==[\"first okapi question\",\"second okapi question\"] and M[0][\"thread\"]==$HS2 and M[1][\"title\"]==\"second okapi question\"' && api '/api/history' | hsj 'len(M)>=2 and len(M)<=250'"
api /api/thread/model "{\"id\":$HS,\"model\":\"sonnet\"}" >/dev/null; sleep 1
LK=$(api /api/new_like "{\"id\":$HS}" | python3 -c "import json,sys; print(json.load(sys.stdin).get('thread',0))")
ok "a thread like this one: its folder, agent, model and mode" "api \"/api/thread?id=$LK\" | python3 -c \"import json,sys; t=json.load(sys.stdin); sys.exit(0 if t['folder']=='$T/hs' and t['agent']=='claude' and t.get('model')=='sonnet' and t.get('mode')=='plan' and $LK!=$HS else 1)\""
api /api/walk "{\"id\":$HS}" >/dev/null; sleep 1; wait_idle $HS >/dev/null
ok "the walk-through: the desktop's request, sent to the agent" "INL 'Walk me through the changes you made in your last turn, file by file and hunk by hunk' 'len(L)==1'"
cat > "$T/hspage.py" <<PY
from playwright.sync_api import sync_playwright
with sync_playwright() as p:
    b = p.chromium.launch(); pg = b.new_page(viewport={"width": 420, "height": 900})
    pg.goto("http://127.0.0.1:$PORT/?t=$TOK"); pg.wait_for_selector("[data-id='$HS2']", timeout=8000); pg.click("[data-id='$HS2']"); pg.wait_for_selector("#hsbtn", timeout=8000)
    pg.click("#hsbtn"); pg.wait_for_selector("#hsq", timeout=5000); pg.fill("#hsq", "okapi"); pg.wait_for_function("document.querySelectorAll('#hslist [data-hs]').length==2", timeout=5000)
    pg.click("#hslist [data-hs='1']"); print("BOX", repr(pg.input_value("#box"))); print("CLOSED", pg.is_hidden("#hsbox"))
    pg.fill("#box", ""); pg.click("#likebtn"); pg.wait_for_function("document.getElementById('title').textContent==='New thread'", timeout=8000); print("LIKE opened"); b.close()
PY
python3 "$T/hspage.py" > "$T/hspage.txt" 2>&1
ok "the remote page: past messages searched, one picked into the box; New thread like this one opened" "grep -q \"BOX 'second okapi question'\" '$T/hspage.txt' && grep -q 'CLOSED True' '$T/hspage.txt' && grep -q 'LIKE opened' '$T/hspage.txt'"
# --- model routing (roadmap 134): a quick and a deep model per agent; a review on the deep one; a UPER loop's stages; kept ---
ok "routing: an agent it doesn't know, refused; none set at first" "api /api/routing '{\"agent\":\"nope\",\"quick\":\"x\"}' | grep -q 'quick' && api /api/routing | grep -q '\"routing\":{}'"
api /api/routing '{"agent":"claude","quick":"haiku","deep":"opus"}' >/dev/null
ok "routing: set and kept in routing.json" "api /api/routing | python3 -c \"import json,sys; r=json.load(sys.stdin)['routing']; sys.exit(0 if r=={'claude':{'quick':'haiku','deep':'opus'}} else 1)\" && grep -q '\"deep\":\\s*\"opus\"' '$T/data/routing.json'"
mkdir -p "$T/rt" && (cd "$T/rt" && git init -q -b main && echo a > a.txt && git add . && git -c user.email=t@t -c user.name=t commit -qm one)
RT=$(api /api/new "{\"folder\":\"$T/rt\",\"agent\":\"codex\"}" | num id)
api /api/send "{\"id\":$RT,\"text\":\"tidy a.txt\"}" >/dev/null; sleep 1
for i in $(seq 1 60); do api "/api/thread?id=$RT" | grep -q '"approval"' && api /api/approve "{\"id\":$RT,\"choice\":0}" >/dev/null; api "/api/thread?id=$RT" | grep -q '"busy":false' && break; sleep 0.3; done
RV2=$(api /api/crossreview "{\"id\":$RT,\"agent\":\"claude\"}" | python3 -c "import json,sys; print(json.load(sys.stdin).get('thread',0))")
sleep 1; wait_idle $RV2 >/dev/null
ok "routing: a review on the reviewer's deep model, said" "[ $RV2 -gt 0 ] && said $RV2 'Model routing: opus for the review.' && api \"/api/thread?id=$RV2\" | grep -q '\"model\":\"opus\"'"
mkdir -p "$T/rtl" && (cd "$T/rtl" && git init -q)
RL=$(api /api/new "{\"folder\":\"$T/rtl\"}" | num id)
RLL=$(api /api/loops "{\"id\":$RL,\"kind\":\"uper\",\"goal\":\"make the port configurable\"}" | python3 -c "import json,sys; j=json.load(sys.stdin); print(j.get('loop', j.get('id', 0)))")
for i in $(seq 1 40); do said $RL 'Model routing: opus for this stage.' && break; sleep 0.3; done
ok "routing: a UPER loop's understanding on the deep model, said" "said $RL 'Model routing: opus for this stage.'"
api /api/loops/stop "{\"loop\":$RLL}" >/dev/null; wait_idle $RL >/dev/null
cat > "$T/rtpage.py" <<PY
from playwright.sync_api import sync_playwright
with sync_playwright() as p:
    b = p.chromium.launch(); pg = b.new_page(viewport={"width": 420, "height": 900})
    pg.goto("http://127.0.0.1:$PORT/?t=$TOK"); pg.wait_for_selector("#rt:not(.hide)", timeout=8000)
    if pg.query_selector("#awx"): pg.click("#awx")
    pg.click("#rt"); pg.wait_for_selector("[data-rt='codex']", timeout=8000)
    print("CLAUDE", pg.input_value("[data-rt='claude'] .rtd"))
    pg.fill("[data-rt='codex'] .rtq", "gpt-mini"); pg.fill("[data-rt='codex'] .rtd", "gpt-big"); pg.click("[data-rt='codex'] .rts")
    pg.wait_for_function("document.querySelector(\"[data-rt='codex'] .rtsaid\").textContent==='Saved.'", timeout=5000); print("SAVED"); b.close()
PY
python3 "$T/rtpage.py" > "$T/rtpage.txt" 2>&1
ok "the remote page: Model routing: each agent's two models, as set; one saved" "grep -q 'CLAUDE opus' '$T/rtpage.txt' && grep -q SAVED '$T/rtpage.txt' && api /api/routing | grep -q '\"codex\":{\"quick\":\"gpt-mini\",\"deep\":\"gpt-big\"}'"
api /api/routing '{"agent":"claude","quick":"","deep":""}' >/dev/null; api /api/routing '{"agent":"codex","quick":"","deep":""}' >/dev/null   # (routing off again for what comes after)
# --- project settings, part 1 (roadmap 135): a new worktree's setup and files; after-turn commands; the before-commit command ---
mkdir -p "$T/ps/conf" && (cd "$T/ps" && git init -q -b main && echo a > a.txt && git add . && git -c user.email=t@t -c user.name=t commit -qm one && echo SECRET=1 > .env && echo '{}' > conf/local.json)
PS=$(api /api/new "{\"folder\":\"$T/ps\"}" | num id)
psj() { python3 -c "import json,sys; j=json.load(sys.stdin); sys.exit(0 if eval(sys.argv[1]) else 1)" "$1"; }
ok "project settings: none at first, for the project's main copy" "api '/api/project_settings?id=$PS' | psj 'j[\"project\"]==\"$T/ps\" and j[\"setup\"]==\"\" and not j[\"quiet\"]'"
api /api/project_settings "{\"id\":$PS,\"setup\":\"echo set up > setup_ran.txt\",\"copy\":\".env\\nconf/local.json\",\"after_turn\":\"echo checked > after_ran.txt\",\"before_commit\":\"test -f ok-to-commit\"}" >/dev/null
ok "project settings: saved, kept in projects.json, said" "api '/api/project_settings?id=$PS' | psj 'j[\"setup\"].startswith(\"echo set up\") and j[\"copy\"]==\".env\\nconf/local.json\" and j[\"before_commit\"]==\"test -f ok-to-commit\"' && grep -q 'ok-to-commit' '$T/data/projects.json' && said $PS 'Saved the project.s settings.'"
PW=$(api /api/new "{\"folder\":\"$T/ps\",\"worktree\":\"ps-wt\"}" | num id); PWF=$(api "/api/thread?id=$PW" | num folder)
api /api/send "{\"id\":$PW,\"text\":\"look at the env\"}" >/dev/null
for i in $(seq 1 60); do said $PW 'Worktree ready' && break; sleep 0.3; done; sleep 1; wait_idle $PW >/dev/null
ok "project settings: a new worktree set up first (its files copied, its commands run), then the message that waited went" "said $PW 'Setting up the new worktree' && said $PW 'Worktree ready (setup took' && [ -f '$PWF/setup_ran.txt' ] && grep -q SECRET '$PWF/.env' && [ -f '$PWF/conf/local.json' ] && INL 'look at the env' 'len(L)==1' && said $PW 'After-turn checks passed'"
ok "project settings: after a turn, the project's after-turn commands ran, said" "[ -f '$PWF/after_ran.txt' ]"
api /api/project_settings "{\"id\":$PS,\"after_turn\":\"echo fine\\nexit 4\\necho never > never.txt\",\"quiet\":true}" >/dev/null
api /api/send "{\"id\":$PW,\"text\":\"and again\"}" >/dev/null; sleep 1; wait_idle $PW >/dev/null
for i in $(seq 1 30); do said $PW 'After the turn: ' && break; sleep 0.3; done
ok "project settings: an after-turn command that fails stops the rest, said with its output" "said $PW 'After the turn: .exit 4. failed (exit 4).' && [ ! -f '$PWF/never.txt' ]"
ok "project settings: a commit that names no check runs the project's: refused while it fails" "api /api/commit '{\"id\":$PS,\"action\":\"commit\",\"message\":\"try\"}' >/dev/null; for i in \$(seq 1 30); do said $PS 'pre-commit check' && break; sleep 0.3; done; said $PS 'Not committed: the pre-commit check .test -f ok-to-commit. failed'"
api /api/project_settings "{\"id\":$PS,\"setup\":\"sleep 1.5\\nexit 3\",\"copy\":\"\"}" >/dev/null
PB=$(api /api/new "{\"folder\":\"$T/ps\",\"worktree\":\"ps-bad\"}" | num id)
api /api/send "{\"id\":$PB,\"text\":\"this waits\"}" >/dev/null
for i in $(seq 1 60); do said $PB 'so this wasn.t sent' && break; sleep 0.3; done
ok "project settings: a setup that fails: said, and the message that waited isn't sent, its text given back" "said $PB '.exit 3. failed (exit 3).' && said $PB 'Worktree setup failed, so this wasn.t sent' && ! INL 'this waits' 'len(L)>=1'"
api /api/project_settings "{\"id\":$PS,\"setup\":\"\",\"after_turn\":\"\",\"before_commit\":\"\",\"quiet\":false}" >/dev/null
cat > "$T/pspage.py" <<PY
from playwright.sync_api import sync_playwright
with sync_playwright() as p:
    b = p.chromium.launch(); pg = b.new_page(viewport={"width": 420, "height": 900})
    pg.goto("http://127.0.0.1:$PORT/?t=$TOK"); pg.wait_for_selector("[data-id='$PS']", timeout=8000); pg.click("[data-id='$PS']"); pg.wait_for_selector("#psbtn", timeout=8000)
    pg.click("#psbtn"); pg.wait_for_selector("#ps_after_turn", timeout=5000); print("PROJ", pg.inner_text("#psproj"))
    pg.fill("#ps_after_turn", "npm test"); pg.check("#ps_quiet"); pg.click("#pssave"); pg.wait_for_function("document.getElementById('pssaid').textContent==='Saved.'", timeout=5000); print("SAVED"); b.close()
PY
python3 "$T/pspage.py" > "$T/pspage.txt" 2>&1
ok "the remote page: Project settings: the fields for the project; saved" "grep -q 'PROJ $T/ps' '$T/pspage.txt' && grep -q SAVED '$T/pspage.txt' && api '/api/project_settings?id=$PS' | psj 'j[\"after_turn\"]==\"npm test\" and j[\"quiet\"]'"
api /api/project_settings "{\"id\":$PS,\"after_turn\":\"\",\"quiet\":false}" >/dev/null
# --- project settings, part 2 (roadmap 136): the webhook told when a turn ends; the daily budget, a heads-up once a day ---
pkill -f "fake_push.py 38891" 2>/dev/null; sleep 0.3
python3 tests/fake_push.py 38891 "$T/hook.log" >/dev/null 2>&1 & HOOKPID=$!; sleep 0.5
mkdir -p "$T/pb" && (cd "$T/pb" && git init -q)
PB2=$(api /api/new "{\"folder\":\"$T/pb\"}" | num id)
ok "project settings: a webhook that isn't an address, or a budget that isn't an amount, refused, nothing changed" "api /api/project_settings '{\"id\":$PB2,\"webhook\":\"hooks.slack.com/x\",\"after_turn\":\"echo no\"}' | grep -q 'http:// or https://' && api /api/project_settings '{\"id\":$PB2,\"budget\":-3}' | grep -q 'amount in dollars' && api '/api/project_settings?id=$PB2' | psj 'j[\"after_turn\"]==\"\" and j[\"webhook\"]==\"\" and j[\"budget\"]==\"\" and j[\"spent_today\"]==0'"
api /api/project_settings "{\"id\":$PB2,\"webhook\":\"http://127.0.0.1:38891/hook\",\"budget\":\"0.02\"}" >/dev/null
ok "project settings: the webhook and the budget kept" "api '/api/project_settings?id=$PB2' | psj 'j[\"webhook\"]==\"http://127.0.0.1:38891/hook\" and j[\"budget\"]==\"0.02\"'"
api /api/send "{\"id\":$PB2,\"text\":\"the first turn\"}" >/dev/null; sleep 1; wait_idle $PB2 >/dev/null
for i in $(seq 1 30); do [ -s "$T/hook.log" ] && break; sleep 0.3; done
ok "project settings: a finished turn posted to the webhook, in the desktop's words; under the budget, nothing said" "python3 -c \"import json,sys; L=[json.loads(l) for l in open('$T/hook.log')]; b=json.loads(L[0]['body']); sys.exit(0 if L[0]['path']=='/hook' and b['text'].startswith('c3code: “') and b['text'].endswith('(Claude) finished a turn.') else 1)\" && ! said $PB2 'over its daily budget' && api '/api/project_settings?id=$PB2' | psj 'abs(j[\"spent_today\"]-0.0123)<1e-9'"
api /api/send "{\"id\":$PB2,\"text\":\"the second turn\"}" >/dev/null; sleep 1; wait_idle $PB2 >/dev/null
api /api/send "{\"id\":$PB2,\"text\":\"the third turn\"}" >/dev/null; sleep 1; wait_idle $PB2 >/dev/null
for i in $(seq 1 30); do [ "$(wc -l < "$T/hook.log")" -ge 3 ] && break; sleep 0.3; done
ok "project settings: past the daily budget, the heads-up said once (nothing stopped); kept for the day" "[ \"\$(api '/api/thread?id=$PB2' | grep -o 'over its daily budget of \$0.02' | wc -l)\" = 1 ] && said $PB2 'has spent .0.02 today' && [ \"\$(wc -l < '$T/hook.log')\" -ge 3 ] && [ -f '$T/data/spend_day.json' ] && api '/api/project_settings?id=$PB2' | psj 'abs(j[\"spent_today\"]-0.0369)<1e-9'"
cat > "$T/pbpage.py" <<PY
from playwright.sync_api import sync_playwright
with sync_playwright() as p:
    b = p.chromium.launch(); pg = b.new_page(viewport={"width": 420, "height": 900})
    pg.goto("http://127.0.0.1:$PORT/?t=$TOK"); pg.wait_for_selector("[data-id='$PB2']", timeout=8000); pg.click("[data-id='$PB2']"); pg.wait_for_selector("#psbtn", timeout=8000)
    pg.click("#psbtn"); pg.wait_for_selector("#ps_budget", timeout=5000); print("SPENT", pg.inner_text("#psspent")); print("HOOK", pg.input_value("#ps_webhook"))
    pg.fill("#ps_budget", "5"); pg.fill("#ps_webhook", "https://example.com/h"); pg.click("#pssave"); pg.wait_for_function("document.getElementById('pssaid').textContent==='Saved.'", timeout=5000); print("SAVED"); b.close()
PY
python3 "$T/pbpage.py" > "$T/pbpage.txt" 2>&1
ok "the remote page: Project settings: the webhook, the daily budget and what's spent today; saved" "grep -q 'SPENT Spent today: .0.04' '$T/pbpage.txt' && grep -q 'HOOK http://127.0.0.1:38891/hook' '$T/pbpage.txt' && grep -q SAVED '$T/pbpage.txt' && api '/api/project_settings?id=$PB2' | psj 'j[\"budget\"]==\"5.00\" and j[\"webhook\"]==\"https://example.com/h\"'"
api /api/project_settings "{\"id\":$PB2,\"webhook\":\"\",\"budget\":0}" >/dev/null
ok "project settings: the webhook and the budget taken off" "api '/api/project_settings?id=$PB2' | psj 'j[\"webhook\"]==\"\" and j[\"budget\"]==\"\"'"
kill $HOOKPID 2>/dev/null
# --- a thread as a web page (roadmap 137): the desktop's page, from the export's Markdown; the page downloads it ---
api "/api/share_page?id=$EX" > "$T/sp.json"
spj() { python3 -c "import json,sys; j=json.load(open(sys.argv[2])); h=j['html']; sys.exit(0 if eval(sys.argv[1]) else 1)" "$1" "$2"; }
ok "web page: named from the title; the desktop's header (agent, model, the folder's name only, the day); the conversation; no script" "spj 'j[\"file\"]==\"explain_ the port_host_.html\" and h.startswith(\"<!doctype html>\") and \"<title>explain: the port/host?</title>\" in h and \"<p>Claude · default model · ex · 20\" in h and \"$T\" not in h and \"exported\" not in h and h.count(\"<h1>\")==1 and \"The port is set\" in h and \"<script\" not in h and \"Shared from c3code.\" in h' '$T/sp.json'"
ok "web page: no such thread: refused" "api '/api/share_page?id=99999' | grep -q 'no such thread'"
cat > "$T/sppage.py" <<PY
from playwright.sync_api import sync_playwright
with sync_playwright() as p:
    b = p.chromium.launch(); pg = b.new_page(viewport={"width": 420, "height": 900}, accept_downloads=True)
    pg.goto("http://127.0.0.1:$PORT/?t=$TOK"); pg.wait_for_selector("[data-id='$EX']", timeout=8000); pg.click("[data-id='$EX']"); pg.wait_for_selector("#sharepgbtn", timeout=8000)
    with pg.expect_download(timeout=8000) as d: pg.click("#sharepgbtn")
    dl = d.value; dl.save_as("$T/sp-dl.html"); print("NAME", dl.suggested_filename)
    v = b.new_page(); v.goto("file://$T/sp-dl.html"); print("H1", v.inner_text("h1")); print("SCRIPTS", v.locator("script").count()); b.close()
PY
python3 "$T/sppage.py" > "$T/sppage.txt" 2>&1
ok "the remote page: Download as a web page: the file, named from the title; it opens as the conversation's page, with no scripts" "grep -q 'NAME explain_ the port_host_.html' '$T/sppage.txt' && grep -q 'H1 explain: the port/host?' '$T/sppage.txt' && grep -q 'SCRIPTS 0' '$T/sppage.txt'"
# --- replay the last turn (roadmap 138): its steps, with the diff or the command and what came back; the desktop's words when there's none ---
mkdir -p "$T/rp/src" && (cd "$T/rp" && git init -q && printf 'const port = 3000;\n' > src/app.js && git add . && git -c user.email=t@t -c user.name=t commit -qm one)
RP=$(api /api/new "{\"folder\":\"$T/rp\"}" | num id)
ok "replay: no turn yet, said" "api '/api/replay?id=$RP' | grep -q 'No turn to replay in this thread yet.'"
api /api/send "{\"id\":$RP,\"text\":\"just answer, no tools\"}" >/dev/null; sleep 1; wait_idle $RP >/dev/null
ok "replay: a turn that only answered, said" "api '/api/replay?id=$RP' | grep -q 'That turn has no steps to replay: the agent only answered.'"
api /api/send "{\"id\":$RP,\"text\":\"change the port and test it\"}" >/dev/null; sleep 1; wait_idle $RP >/dev/null
rpj() { api "/api/replay?id=$RP" | python3 -c "import json,sys; j=json.load(sys.stdin); S=j['steps']; sys.exit(0 if eval(sys.argv[1]) else 1)" "$1"; }
ok "replay: the turn's steps in order, in the desktop's words: the edit as a diff, the command, and what came back from each" "rpj 'len(S)==2 and S[0][\"word\"]==\"Edited\" and S[0][\"path\"]==\"src/app.js\" and S[0][\"lang\"]==\"diff\" and \"-const port = 3000;\" in S[0][\"body\"] and \"+const port = 8080;\" in S[0][\"body\"] and \"has been updated\" in S[0][\"result\"] and S[1][\"word\"]==\"Ran\" and S[1][\"body\"]==\"npm test\" and S[1][\"result\"]==\"3 passing\" and j[\"undo\"] and not j[\"busy\"]'"
mkdir -p "$T/rpx" && (cd "$T/rpx" && git init -q && echo a > app.js && git add . && git -c user.email=t@t -c user.name=t commit -qm one)
RPX=$(api /api/new "{\"folder\":\"$T/rpx\",\"agent\":\"codex\",\"mode\":\"auto\"}" | num id)
api /api/send "{\"id\":$RPX,\"text\":\"do the task\"}" >/dev/null
for i in $(seq 1 40); do api "/api/thread?id=$RPX" | grep -q '"approval"' && api /api/approve "{\"id\":$RPX,\"choice\":0}" >/dev/null; api "/api/thread?id=$RPX" | grep -q '"busy":false' && break; sleep 0.4; done
ok "replay: Codex's turn too: its command (what it said back) and its edit (the file, the diff)" "api '/api/replay?id=$RPX' | python3 -c \"import json,sys; S=json.load(sys.stdin)['steps']; c=[x for x in S if x['word']=='Ran']; e=[x for x in S if x['word']=='Edited']; sys.exit(0 if c and c[0]['body'].startswith('npm test') and 'passed' in c[0]['result'] and e and e[0]['path'].endswith('app.js') and e[0]['lang']=='diff' and '+const port' in e[0]['body'] else 1)\""
cat > "$T/rppage.py" <<PY
from playwright.sync_api import sync_playwright
with sync_playwright() as p:
    b = p.chromium.launch(); pg = b.new_page(viewport={"width": 420, "height": 900})
    pg.goto("http://127.0.0.1:$PORT/?t=$TOK"); pg.wait_for_selector("[data-id='$RP']", timeout=8000); pg.click("[data-id='$RP']"); pg.wait_for_selector("#rpbtn", timeout=8000)
    pg.click("#rpbtn"); pg.wait_for_selector("#rpbox", timeout=5000)
    print("N1", pg.inner_text("#rpn")); print("W1", pg.inner_text("#rpwhat")); print("ADD", pg.locator("#rpbody .a").count(), pg.locator("#rpbody .d").count()); print("UNDO", pg.locator("#rpundo").count())
    pg.click("#rpnext"); print("N2", pg.inner_text("#rpn")); print("W2", pg.inner_text("#rpwhat")); print("R2", pg.inner_text("#rpres")); print("NEXTOFF", pg.is_disabled("#rpnext"))
    pg.click("#rpprev"); pg.click("#rpplay"); pg.wait_for_function("document.getElementById('rpn').textContent==='Step 2 of 2'", timeout=4000); print("PLAYED"); b.close()
PY
python3 "$T/rppage.py" > "$T/rppage.txt" 2>&1
ok "the remote page: Replay the last turn: a step at a time (the diff coloured), Previous and Next, Play to the end, Undo offered" "grep -q 'N1 Step 1 of 2' '$T/rppage.txt' && grep -q 'W1 Edited src/app.js' '$T/rppage.txt' && grep -q 'ADD 1 1' '$T/rppage.txt' && grep -q 'UNDO 1' '$T/rppage.txt' && grep -q 'W2 Ran npm test' '$T/rppage.txt' && grep -q 'R2 3 passing' '$T/rppage.txt' && grep -q 'NEXTOFF True' '$T/rppage.txt' && grep -q PLAYED '$T/rppage.txt'"
# --- background processes (roadmap 139): started in the thread's folder, their output kept, their end said; stopped, started again, sent to the agent ---
mkdir -p "$T/bp" && (cd "$T/bp" && git init -q && echo hi > here.txt)
BP=$(api /api/new "{\"folder\":\"$T/bp\"}" | num id)
bpj() { python3 -c "import json,sys; j=json.load(sys.stdin); P=j.get('procs',[]); sys.exit(0 if eval(sys.argv[1]) else 1)" "$1"; }
ok "background processes: a command that isn't one line, refused" "api /api/procs '{\"id\":$BP,\"command\":\"\"}' | grep -q 'one line' && api /api/procs '{\"id\":$BP,\"command\":\"a\\nb\"}' | grep -q 'one line'"
N1=$(api /api/procs "{\"id\":$BP,\"command\":\"cat here.txt; for i in 1 2 3; do echo tick \$i; sleep 0.2; done; exit 3\"}" | num n)
for i in $(seq 1 30); do api "/api/procs?id=$BP" | bpj 'P and not P[0]["running"]' && break; sleep 0.3; done
ok "background processes: run in the thread's folder; its output kept; how it ended, said in the thread" "api '/api/procs?id=$BP&n=$N1' | bpj 'j[\"output\"]==\"hi\\ntick 1\\ntick 2\\ntick 3\\n\" and P[0][\"code\"]==3 and P[0][\"folder\"]==\"$T/bp\"' && said $BP 'Started a background process' && said $BP 'exited (code 3)'"
N2=$(api /api/procs "{\"id\":$BP,\"command\":\"echo serving on 5173; sleep 60 # bp$$\"}" | num n); sleep 0.6
ok "background processes: a long one, running, with its output so far" "api '/api/procs?id=$BP&n=$N2' | bpj 'any(p[\"n\"]==$N2 and p[\"running\"] for p in P) and j[\"output\"]==\"serving on 5173\\n\"'"
api /api/procs/act "{\"id\":$BP,\"n\":$N2,\"act\":\"send\"}" >/dev/null
api /api/send "{\"id\":$BP,\"text\":\"is the dev server up\"}" >/dev/null; sleep 1; wait_idle $BP >/dev/null
ok "background processes: its output sent to the agent with the next message, in the desktop's words" "said $BP 'goes to the agent with your next message' && INL 'is the dev server up' 'any(\"Output of the background process\" in l and \"still running, last all lines\" in l and \"serving on 5173\" in l for l in L)'"
api /api/procs/act "{\"id\":$BP,\"n\":$N2,\"act\":\"restart\"}" >/dev/null; sleep 0.6
ok "background processes: started again, its output afresh" "said $BP 'Started .echo serving on 5173; sleep 60 # bp$$. again' && api '/api/procs?id=$BP&n=$N2' | bpj 'j[\"output\"]==\"serving on 5173\\n\" and any(p[\"n\"]==$N2 and p[\"running\"] for p in P)'"
api /api/procs/act "{\"id\":$BP,\"n\":$N2,\"act\":\"stop\"}" >/dev/null
for i in $(seq 1 20); do said $BP 'Stopped .echo serving' && break; sleep 0.3; done
ok "background processes: stopped (the whole tree), said as stopped, not as an error" "said $BP 'Stopped .echo serving on 5173; sleep 60 # bp$$.' && ! pgrep -f 'sleep 60 # bp$$' >/dev/null && api '/api/procs?id=$BP' | bpj 'not any(p[\"running\"] for p in P)'"
ok "background processes: what isn't one of this thread's, or isn't an action, refused" "api /api/procs/act '{\"id\":$BP,\"n\":999,\"act\":\"stop\"}' | grep -q 'no such background process' && api /api/procs/act '{\"id\":$BP,\"n\":$N2,\"act\":\"explode\"}' | grep -q 'stop, restart or send'"
for k in 1 2 3 4 5 6 7 8; do api /api/procs "{\"id\":$BP,\"command\":\"sleep 30 # bp$$\"}" >/dev/null; done
ok "background processes: eight at most, an exited one making room; a ninth refused" "api /api/procs '{\"id\":$BP,\"command\":\"sleep 30 # bp$$\"}' | grep -q 'Too many background processes'"
for n in $(api "/api/procs?id=$BP" | python3 -c "import json,sys; print(' '.join(str(p['n']) for p in json.load(sys.stdin)['procs'] if p['running']))"); do api /api/procs/act "{\"id\":$BP,\"n\":$n,\"act\":\"stop\"}" >/dev/null; done; sleep 1
cat > "$T/bppage.py" <<PY
from playwright.sync_api import sync_playwright
with sync_playwright() as p:
    b = p.chromium.launch(); pg = b.new_page(viewport={"width": 420, "height": 900})
    pg.goto("http://127.0.0.1:$PORT/?t=$TOK"); pg.wait_for_selector("[data-id='$BP']", timeout=8000); pg.click("[data-id='$BP']"); pg.wait_for_selector("#bpbtn", timeout=8000)
    pg.click("#bpbtn"); pg.wait_for_selector("#bpcmd", timeout=5000)
    pg.fill("#bpcmd", "echo from the page; sleep 1; echo later; sleep 40 # bpp$$"); pg.click("#bpgo")
    pg.wait_for_function("document.getElementById('bpout') && document.getElementById('bpout').textContent.includes('later')", timeout=8000); print("FOLLOWED")
    pg.click("[data-bpact='stop'][data-bpn]"); pg.wait_for_function("document.getElementById('bpbox') && document.getElementById('bpbox').textContent.includes('Start again')", timeout=8000); print("STOPPED"); b.close()
PY
python3 "$T/bppage.py" > "$T/bppage.txt" 2>&1
ok "the remote page: Background processes: one started, its output followed as it grows; stopped" "grep -q FOLLOWED '$T/bppage.txt' && grep -q STOPPED '$T/bppage.txt' && ! pgrep -f 'sleep 40 # bpp$$' >/dev/null"
# --- GitHub and Linear (roadmap 140): a repository's open GitHub issues into a Linear team, each once and linked back; a Linear issue to GitHub ---
pkill -f "fake_linear.py 38896" 2>/dev/null; sleep 0.3
python3 tests/fake_linear.py 38896 "$T/linear2.log" >/dev/null 2>&1 & LIN2PID=$!; sleep 0.5
api /api/linear '{"key":"lin_api_testkey"}' >/dev/null; for i in $(seq 1 30); do api /api/linear | grep -q '"checking"' || break; sleep 0.3; done
mkdir -p "$T/bin"; [ -f "$T/bin/gh" ] && cp "$T/bin/gh" "$T/gh.keep2"
cat > "$T/bin/gh" <<'GH'
#!/bin/sh
# a stand-in GitHub CLI: its open issues; "issue create" logged, the new issue printed
case "$1 $2" in
  "issue list") echo '[{"number":12,"title":"Login fails with an empty password","body":"Steps: submit the form with no password.","url":"https://github.com/me/app/issues/12"},{"number":15,"title":"Server crashes when PORT isn'"'"'t a number","body":"PORT=abc npm start","url":"https://github.com/me/app/issues/15"}]' ;;
  "issue create") printf '%s\n' "$@" > "$GH_LOG_DIR/gh_create.txt"; shift 2; while [ $# -gt 0 ]; do [ "$1" = "--body-file" ] && cat "$2" > "$GH_LOG_DIR/gh_body.txt"; shift; done; echo "https://github.com/me/app/issues/99" ;;
  *) echo "unknown" >&2; exit 1 ;;
esac
GH
sed -i "s#\$GH_LOG_DIR#$T#g" "$T/bin/gh"; chmod +x "$T/bin/gh"
mkdir -p "$T/ghl" && (cd "$T/ghl" && git init -q)
GL=$(api /api/new "{\"folder\":\"$T/ghl\"}" | num id)
ok "GitHub and Linear: a team, or an issue, that isn't one, refused" "api /api/linear/gh2lin '{\"id\":$GL}' | grep -q 'Which team' && api /api/linear/lin2gh '{\"id\":$GL,\"issue\":\"a b\"}' | grep -q 'Which issue'"
api /api/linear/gh2lin "{\"id\":$GL,\"team\":\"ENG\"}" >/dev/null
for i in $(seq 1 30); do said $GL 'Copied 2 GitHub issues' && break; sleep 0.3; done
ok "GitHub and Linear: the open GitHub issues, each a Linear issue in the team, from GitHub said under its description; said" "said $GL 'Copied 2 GitHub issues to Linear (team ENG), each linked back.' && python3 -c \"import json,sys; L=[json.loads(l) for l in open('$T/linear2.log')]; C=[x for x in L if x['op']=='create']; sys.exit(0 if len(C)==2 and C[1]['title']==\\\"Server crashes when PORT isn't a number\\\" and C[0]['description'].endswith('From GitHub: https://github.com/me/app/issues/12') else 1)\" && grep -q 'gh:https://github.com/me/app/issues/12' '$T/data/linear_links.json'"
api /api/linear/gh2lin "{\"id\":$GL,\"team\":\"ENG\"}" >/dev/null
for i in $(seq 1 30); do said $GL 'Nothing new to copy' && break; sleep 0.3; done
ok "GitHub and Linear: each once: nothing new the second time, said" "said $GL 'Nothing new to copy: every open GitHub issue is in Linear already.' && [ \$(grep -c '\"create\"' '$T/linear2.log') = 2 ]"
api /api/linear/lin2gh "{\"id\":$GL,\"issue\":\"ENG-42\"}" >/dev/null
for i in $(seq 1 30); do said $GL 'Copied ENG-42 to GitHub' && break; sleep 0.3; done
ok "GitHub and Linear: a Linear issue to GitHub (\"ENG-42: title\", its description, from Linear), the GitHub issue on the Linear issue; said" "said $GL 'Copied ENG-42 to GitHub: https://github.com/me/app/issues/99 (linked on the Linear issue)' && grep -qx 'ENG-42: Validate the PORT setting' '$T/gh_create.txt' && grep -q 'From Linear: https://linear.app/acme/issue/ENG-42' '$T/gh_body.txt' && grep -q '\"op\": \"attach\", \"issue\": \"ENG-42\", \"url\": \"https://github.com/me/app/issues/99\"' '$T/linear2.log'"
cat > "$T/ghlpage.py" <<PY
from playwright.sync_api import sync_playwright
with sync_playwright() as p:
    b = p.chromium.launch(); pg = b.new_page(viewport={"width": 420, "height": 900})
    pg.goto("http://127.0.0.1:$PORT/?t=$TOK"); pg.wait_for_selector("[data-id='$GL']", timeout=8000); pg.click("[data-id='$GL']"); pg.wait_for_selector("#lngh2btn", timeout=8000)
    pg.click("#lnl2gbtn"); pg.wait_for_selector("#lnsx", timeout=5000); pg.fill("#lnsx", "ENG-43"); pg.click("#lnsgo")
    pg.wait_for_function("document.body.innerText.includes('Copied ENG-43 to GitHub: https://github.com/me/app/issues/99')", timeout=8000); print("COPIED"); b.close()
PY
python3 "$T/ghlpage.py" > "$T/ghlpage.txt" 2>&1
ok "the remote page: Copy GitHub issues to Linear, and a Linear issue to GitHub, beside the spec's Linear buttons" "grep -q COPIED '$T/ghlpage.txt'"
kill $LIN2PID 2>/dev/null; [ -f "$T/gh.keep2" ] && cp "$T/gh.keep2" "$T/bin/gh"
# --- Ralph and triage loops (roadmap 141): the same prompt in a fresh session each time; tickets triaged ten a turn, the results most urgent first, some onto the board ---
mkdir -p "$T/rl" "$T/tri" && (cd "$T/rl" && git init -q) && (cd "$T/tri" && git init -q && echo x > x.txt && git add . && git -c user.email=t@t -c user.name=t commit -qm one)
RL=$(api /api/new "{\"folder\":\"$T/rl\"}" | num id)
ok "Ralph: no prompt, refused, said why" "api /api/loops '{\"id\":$RL,\"kind\":\"ralph\"}' | grep -q 'a prompt, please'"
api /api/loops "{\"id\":$RL,\"kind\":\"ralph\",\"goal\":\"tidy one thing\",\"max_iterations\":2}" >/dev/null
for i in $(seq 1 60); do said $RL 'Loop .* after 2 iterations' && break; sleep 0.4; done
ok "Ralph: started as Ralph; the same prompt again, in a fresh session" "said $RL 'Loop started (Ralph: the same prompt, a fresh session each time)' && said $RL 'Loop iteration 2 (fresh session)' && INL 'tidy one thing' 'len(L)>=2'"
TRI=$(api /api/new "{\"folder\":\"$T/tri\"}" | num id)
TKS=$(python3 -c "import json; print(json.dumps('\n'.join(('Ticket %d: server crash at boot' % i) if i % 3 == 0 else ('Ticket %d: login fails on step %d' % (i, i)) if i % 2 else ('Ticket %d: a nicer colour' % i) for i in range(1, 13))))")
ok "triage: nothing to triage, refused, said why" "api /api/loops '{\"id\":$TRI,\"kind\":\"triage\",\"tickets\":\"   \"}' | grep -q 'No tickets'"
api /api/loops "{\"id\":$TRI,\"kind\":\"triage\",\"tickets\":$TKS}" >/dev/null
for i in $(seq 1 60); do api "/api/loops/triage?id=$TRI" | grep -q '"state":"done"' && break; sleep 0.4; done
trj() { api "/api/loops/triage?id=$TRI" | python3 -c "import json,sys; j=json.load(sys.stdin); R=j['results']; sys.exit(0 if eval(sys.argv[1]) else 1)" "$1"; }
ok "triage: loaded, ten tickets a turn, each batch collected as the desktop says it" "said $TRI 'Loaded 12 tickets.' && said $TRI 'Triaged 10 of 12 tickets so far.' && said $TRI 'Triaged 12 of 12 tickets so far.' && said $TRI 'every ticket is triaged'"
ok "triage: the results most urgent first, and the desktop's Markdown table" "trj 'j[\"tickets\"]==12 and j[\"triaged\"]==12 and [r[\"priority\"] for r in R]==sorted(r[\"priority\"] for r in R) and R[0][\"id\"]==\"T3\" and j[\"markdown\"].startswith(\"Ticket triage: 12 tickets, most urgent first.\") and \"| T3 | Ticket 3: server crash at boot | bug | P0 |\" in j[\"markdown\"]' && said $TRI 'Ticket triage: 12 tickets, most urgent first.'"
api /api/loops/triage/board "{\"id\":$TRI,\"tickets\":[\"T3\",\"T1\"]}" >/dev/null
ok "triage: two onto the board's backlog, as the desktop's cards" "said $TRI 'Added 2 tickets to the board.s backlog.' && api /api/board | grep -q 'Fix ticket T3: Ticket 3: server crash at boot' && api /api/board | grep -q 'Fix ticket T1: Ticket 1: login fails on step 1'"
mkdir -p "$T/bin"; [ -f "$T/bin/gh" ] && cp "$T/bin/gh" "$T/gh.keep3"
printf '#!/bin/sh\ncase "$1 $2" in\n  "issue list") echo %s ;;\n  "issue edit") echo "$@" >> %s ;;\n  *) exit 1 ;;\nesac\n' "'[{\"number\":12,\"title\":\"Login fails with an empty password\",\"body\":\"Steps.\"},{\"number\":15,\"title\":\"Server crashes when PORT is not a number\",\"body\":\"PORT=abc\"}]'" "$T/gh_edit.txt" > "$T/bin/gh"; chmod +x "$T/bin/gh"
TRG=$(api /api/new "{\"folder\":\"$T/tri\"}" | num id)
api /api/loops "{\"id\":$TRG,\"kind\":\"triage\"}" >/dev/null
for i in $(seq 1 60); do api "/api/loops/triage?id=$TRG" | grep -q '"state":"done"' && break; sleep 0.4; done
ok "triage: no tickets given, the repository's open GitHub issues" "said $TRG 'Loaded 2 tickets.' && api '/api/loops/triage?id=$TRG' | python3 -c \"import json,sys; R=json.load(sys.stdin)['results']; sys.exit(0 if [r['id'] for r in R]==['15','12'] else 1)\""
api /api/loops/triage/label "{\"id\":$TRG,\"tickets\":[\"15\",\"12\"]}" >/dev/null
for i in $(seq 1 30); do said $TRG 'Labelled 2 of 2' && break; sleep 0.3; done
ok "triage: labelled on GitHub (each issue's type and priority, gh issue edit), said" "said $TRG 'Labelled 2 of 2 issues on GitHub.' && grep -qx 'issue edit 15 --add-label bug --add-label P0' '$T/gh_edit.txt' && grep -qx 'issue edit 12 --add-label bug --add-label P1' '$T/gh_edit.txt'"
[ -f "$T/gh.keep3" ] && cp "$T/gh.keep3" "$T/bin/gh"
api /api/loops/triage/fix "{\"id\":$TRI,\"tickets\":[\"T3\",\"T1\"]}" >/dev/null
for i in $(seq 1 60); do api /api/board | python3 -c "import json,sys; b=json.load(sys.stdin)['batch']; sys.exit(0 if b['queued']+b['running']==0 and b['done']+b['failed']>=2 else 1)" && break; sleep 0.5; done
ok "triage: two fixed as a task batch, each in its own worktree, the desktop's task with the ticket's own text" "said $TRI 'Fixing 2 tickets: a task batch, two at a time, each in its own worktree.' && INL 'Fix ticket T3: Ticket 3: server crash at boot' 'any(\"The ticket:\" in l and \"#T3 Ticket 3: server crash at boot\" in l and \"references the ticket\" in l for l in L)' && INL 'Fix ticket T1: Ticket 1' 'len(L)>=1'"
cat > "$T/tripage.py" <<PY
from playwright.sync_api import sync_playwright
with sync_playwright() as p:
    b = p.chromium.launch(); pg = b.new_page(viewport={"width": 420, "height": 900})
    pg.goto("http://127.0.0.1:$PORT/?t=$TOK"); pg.wait_for_selector("[data-id='$TRI']", timeout=8000); pg.click("[data-id='$TRI']"); pg.wait_for_selector("#trresbtn", timeout=8000)
    pg.click("#trresbtn"); pg.wait_for_selector("#tribox", timeout=5000); print("FIRST", pg.locator("#tribox label.trr").first.inner_text().split("\n")[0])
    pg.check("[data-tri='T6']"); pg.click("#tribd"); pg.wait_for_function("document.getElementById('trisaid').textContent.startsWith('Added 1 ticket')", timeout=5000); print("ADDED")
    pg.click("#trix"); pg.click("#tribtn"); pg.fill("#lpin", "Ticket A: the page is blank"); pg.click("#lpgo")
    pg.wait_for_function("document.body.innerText.includes('Loaded 1 ticket.')", timeout=8000); print("STARTED"); b.close()
PY
python3 "$T/tripage.py" > "$T/tripage.txt" 2>&1
ok "the remote page: ticket triage: the results most urgent first; one onto the board; a triage started from pasted tickets" "grep -q 'FIRST *P0 #T3 Ticket 3: server crash at boot' '$T/tripage.txt' && grep -q ADDED '$T/tripage.txt' && grep -q STARTED '$T/tripage.txt' && api /api/board | grep -q 'Fix ticket T6'"
# --- reviewing the changes on the remote page (roadmap 143): the files, a diff, what changed, a file put back, a commit ---
mkdir -p "$T/rv" && (cd "$T/rv" && git init -q && printf 'const port = 3000;\nmodule.exports = port;\n' > app.js && git add . && git -c user.email=t@t -c user.name=t commit -qm one && git config user.email t@t && git config user.name t && printf 'const port = 8080;\nmodule.exports = port;\n' > app.js && echo scratch > scratch.txt)
RV=$(api /api/new "{\"folder\":\"$T/rv\"}" | num id)
cat > "$T/rvpage.py" <<PY
from playwright.sync_api import sync_playwright
with sync_playwright() as p:
    b = p.chromium.launch(); pg = b.new_page(viewport={"width": 420, "height": 900})
    pg.goto("http://127.0.0.1:$PORT/?t=$TOK"); pg.wait_for_selector("[data-id='$RV']", timeout=8000); pg.click("[data-id='$RV']"); pg.wait_for_selector("#chbtn", timeout=8000)
    pg.click("#chbtn"); pg.wait_for_selector("#chbox", timeout=5000)
    print("FILES", pg.locator("[data-chf]").count(), pg.inner_text("#chbox p.s"))
    print("DIFF", pg.locator("#chdiff .a").count(), pg.locator("#chdiff .d").count(), "8080" in pg.inner_text("#chdiff"))
    pg.click("#chwhy"); pg.wait_for_function("document.getElementById('chexp').textContent.length>10", timeout=5000); print("EXPLAINED")
    pg.click("[data-chf='scratch.txt']"); pg.wait_for_function("document.getElementById('chrev') && document.getElementById('chrev').textContent.startsWith('Remove this new file')", timeout=5000)
    pg.click("#chrev"); pg.click("#chrev"); pg.wait_for_function("document.querySelectorAll('[data-chf]').length===1", timeout=5000); print("REMOVED")
    pg.click("#chdraft"); pg.wait_for_function("document.getElementById('chmsg').value.length>0", timeout=5000); print("DRAFTED")
    pg.fill("#chmsg", "Make the port 8080"); pg.click("[data-cha='commit']")
    pg.wait_for_function("document.getElementById('chbox') && document.getElementById('chbox').textContent.includes('Nothing changed: everything is committed.')", timeout=10000); print("COMMITTED"); b.close()
PY
python3 "$T/rvpage.py" > "$T/rvpage.txt" 2>&1
ok "the remote page: Review changes: the changed files, a diff coloured, what changed, a new file removed, a message drafted, a commit made" "grep -q 'FILES 2 2 files changed' '$T/rvpage.txt' && grep -q 'DIFF 1 1 True' '$T/rvpage.txt' && grep -q EXPLAINED '$T/rvpage.txt' && grep -q REMOVED '$T/rvpage.txt' && grep -q DRAFTED '$T/rvpage.txt' && grep -q COMMITTED '$T/rvpage.txt' && [ ! -e '$T/rv/scratch.txt' ] && git -C '$T/rv' log -1 --format=%s | grep -qx 'Make the port 8080'"
# --- loops on the remote page (roadmap 144): a thread's loops; paused, resumed, stopped; one started from the page ---
mkdir -p "$T/lpg" && (cd "$T/lpg" && git init -q)
LPG=$(api /api/new "{\"folder\":\"$T/lpg\"}" | num id)
api /api/loops "{\"id\":$LPG,\"kind\":\"custom\",\"goal\":\"tidy the loop page\",\"check\":\"sleep 1\",\"max_iterations\":40}" >/dev/null
cat > "$T/lppage.py" <<PY
from playwright.sync_api import sync_playwright
with sync_playwright() as p:
    b = p.chromium.launch(); pg = b.new_page(viewport={"width": 420, "height": 1100})
    pg.goto("http://127.0.0.1:$PORT/?t=$TOK"); pg.wait_for_selector("[data-id='$LPG']", timeout=8000); pg.click("[data-id='$LPG']"); pg.wait_for_selector("#loopsbtn", timeout=8000)
    pg.click("#loopsbtn"); pg.wait_for_selector("#lpbox", timeout=5000); print("ROW", pg.inner_text("#lpbox .lpr").split("\n")[0])
    pg.click("[data-lpa='pause']"); pg.wait_for_function("document.getElementById('lpbox') && document.getElementById('lpbox').textContent.includes('Custom · paused')", timeout=8000); print("PAUSED")
    pg.click("[data-lpa='pause']"); pg.wait_for_function("document.getElementById('lpbox') && !document.getElementById('lpbox').textContent.includes('Custom · paused')", timeout=8000); print("RESUMED")
    pg.click("[data-lpa='stop']"); pg.click("[data-lpa='stop']"); pg.wait_for_function("document.getElementById('lpbox') && document.getElementById('lpbox').textContent.includes('Custom · stopped')", timeout=8000); print("STOPPED")
    pg.select_option("#lpkind", "qa"); pg.fill("#lpcheck", "true"); pg.click("#lpstart")
    pg.wait_for_function("document.getElementById('lpbox') && document.getElementById('lpbox').textContent.includes('QA · done')", timeout=15000); print("QADONE"); b.close()
PY
python3 "$T/lppage.py" > "$T/lppage.txt" 2>&1
ok "the remote page: Loops: the thread's loop, paused, resumed and stopped (asked twice); a QA loop started from the page, done" "grep -q 'ROW Custom' '$T/lppage.txt' && grep -q PAUSED '$T/lppage.txt' && grep -q RESUMED '$T/lppage.txt' && grep -q STOPPED '$T/lppage.txt' && grep -q QADONE '$T/lppage.txt' && said $LPG 'Loop stopped after'"
# --- the board and task batches on the remote page (roadmap 145): its columns; a card added, edited, removed, started; a batch started and stopped ---
mkdir -p "$T/bdp" && (cd "$T/bdp" && git init -q -b main && git config user.name t && git config user.email t@t && echo start > README.md && git add -A && git commit -qm init)
cat > "$T/bdpage.py" <<PY
from playwright.sync_api import sync_playwright
said = "document.getElementById('bdsaid') && document.getElementById('bdsaid').textContent"
with sync_playwright() as p:
    b = p.chromium.launch(); pg = b.new_page(viewport={"width": 420, "height": 1400})
    pg.goto("http://127.0.0.1:$PORT/?t=$TOK"); pg.wait_for_selector("#bd:not(.hide)", timeout=8000); pg.click("#bd"); pg.wait_for_selector("#bdcols", timeout=5000)
    pg.fill("#bdtext", "first card"); pg.fill("#bdfolder", "$T/bdp"); pg.click("#bdadd"); pg.wait_for_function(said + "==='Added to the backlog.'", timeout=5000)
    pg.select_option("#bdproj", "$T/bdp"); pg.wait_for_function("document.getElementById('bdcols') && document.getElementById('bdproj').value==='$T/bdp'", timeout=5000)
    print("COLS", pg.locator(".bdc").count(), pg.locator(".bdk").count(), "|".join(x.split(" (")[0] for x in pg.locator(".bdc > b").all_inner_texts()))
    pg.click("[data-bded]"); pg.fill("#bdtext", "first card, edited"); pg.click("#bdadd"); pg.wait_for_function(said + "==='Saved.'", timeout=5000); print("EDITED", pg.inner_text(".bdk span"))
    pg.fill("#bdtext", "second card"); pg.click("#bdadd"); pg.wait_for_function(said + "==='Added to the backlog.'", timeout=5000)
    rm = pg.locator(".bdk", has_text="second card").locator("[data-bdrm]"); rm.click(); rm.click(); pg.wait_for_function(said + "==='Removed.'", timeout=5000); print("REMOVED", pg.locator(".bdk").count())
    pg.locator(".bdk", has_text="first card, edited").locator("select").select_option("2"); pg.wait_for_function("document.getElementById('title').textContent!=='Board'", timeout=10000); print("STARTED", pg.inner_text("#title"))
    pg.click("#back"); pg.wait_for_selector("#bd:not(.hide)", timeout=8000); pg.click("#bd"); pg.wait_for_selector("#bdtasks", timeout=5000)
    pg.fill("#bdtasks", "think hard about one\nthink hard about two"); pg.fill("#bdpar", "1"); pg.click("#bdbstart"); pg.wait_for_function(said + "==='The batch started.'", timeout=5000); print("BATCH", pg.inner_text("#bdbatch"))
    pg.click("#bdstop"); pg.click("#bdstop"); pg.wait_for_function(said + ".startsWith('Stopped')", timeout=5000); print("BSTOPPED"); b.close()
PY
python3 "$T/bdpage.py" > "$T/bdpage.txt" 2>&1
ok "the remote page: the board: its six columns; a backlog card added, edited, removed (asked twice), moved to Working and started in its own worktree" "grep -q 'COLS 6 1 Backlog|Queued|Working|Needs you|Review|Done' '$T/bdpage.txt' && grep -q 'EDITED first card, edited' '$T/bdpage.txt' && grep -q 'REMOVED 1' '$T/bdpage.txt' && grep -q 'STARTED first card, edited' '$T/bdpage.txt' && api '/api/board?project=$T/bdp' | python3 -c \"import json,sys; c=json.load(sys.stdin)['cards']; f=[x for x in c if x['text']=='first card, edited']; assert [x['kind'] for x in f]==['thread'] and f[0].get('branch','').startswith('c3/') and not [x for x in c if x['kind']=='backlog'], c\""
ok "the remote page: a task batch started (one at a time, its counts) and stopped (asked twice)" "grep -q 'BATCH Task batch: running · 1 queued, 1 running, 0 done, 0 failed · claude, 1 at a time' '$T/bdpage.txt' && grep -q BSTOPPED '$T/bdpage.txt'"
# --- races on the remote page (roadmap 146): started from a thread, the attempts compared, the judge asked, one kept ---
mkdir -p "$T/rcp" && (cd "$T/rcp" && git init -q -b main && git config user.email t@t && git config user.name T && echo v0 > a.txt && printf 'fake_*\n' > .gitignore && git add -A && git commit -qm init)
RCP=$(api /api/new "{\"folder\":\"$T/rcp\"}" | num id)
cat > "$T/rcpage.py" <<PY
from playwright.sync_api import sync_playwright
box = "document.getElementById('rcbox') && document.getElementById('rcbox').textContent"
with sync_playwright() as p:
    b = p.chromium.launch(); pg = b.new_page(viewport={"width": 420, "height": 1200})
    pg.goto("http://127.0.0.1:$PORT/?t=$TOK"); pg.wait_for_selector("#bd:not(.hide)", timeout=8000); pg.wait_for_selector("[data-id='$RCP']", timeout=8000); pg.click("[data-id='$RCP']"); pg.wait_for_selector("#racebtn", timeout=8000)
    pg.click("#racebtn"); pg.wait_for_selector("#rcask", timeout=5000); pg.click("#rcgo"); pg.wait_for_function("document.getElementById('rcsaid').textContent.startsWith('Tick')||document.getElementById('rcsaid').textContent.includes('task')||document.activeElement.id==='rctask'", timeout=3000); print("ASKED")
    pg.fill("#rctask", "touch a file"); pg.click("#rcgo"); pg.wait_for_function(box + " && document.getElementById('rcsaid2').textContent.includes('started: 2 attempts')", timeout=8000); print("STARTED")
    import json, time, urllib.request
    def call(path, body=None):
        rq = urllib.request.Request("http://127.0.0.1:$PORT" + path, data=json.dumps(body).encode() if body is not None else None, headers={"Authorization": "Bearer $TOK", "Content-Type": "application/json"})
        return json.load(urllib.request.urlopen(rq))
    for _ in range(80):   # Codex asks before it writes: allowed, as you would from its thread
        if pg.locator("[data-rj]").count(): break
        for a in [r for r in call("/api/races")["races"] if r["task"] == "touch a file"][0]["attempts"]:
            if a["state"] == "needs you": call("/api/approve", {"id": a["thread"], "choice": 0})
        time.sleep(0.25)
    try: pg.wait_for_selector("[data-rj]", timeout=10000)
    except Exception: print("BOX", pg.inner_text("#rcbox")); raise
    print("DONE", " | ".join(x.split(" Open")[0] for x in pg.locator(".rcr").first.locator(".lpr").all_inner_texts()))
    pg.click("[data-rj]"); pg.wait_for_function("(document.getElementById('rcbox')||{textContent:'The judge is reading the attempts…'}).textContent.indexOf('The judge is reading the attempts…') < 0 && !!document.querySelector('[data-rk]')", timeout=20000); print("JUDGED")
    k = pg.locator(".rcr").first.locator("[data-rk]").first; k.click(); k = pg.locator(".rcr").first.locator("[data-rk]").first; k.click()
    pg.wait_for_function(box + " && " + box + ".includes('· kept')", timeout=10000); print("KEPT", pg.inner_text("#rcsaid2")); b.close()
PY
python3 "$T/rcpage.py" > "$T/rcpage.txt" 2>&1
ok "the remote page: a race of Claude Code and Codex started from a thread; both finished, compared; the judge asked; the first kept, the other discarded" "grep -q ASKED '$T/rcpage.txt' && grep -q STARTED '$T/rcpage.txt' && grep -q 'DONE 1. Claude' '$T/rcpage.txt' && grep -q 'file, +' '$T/rcpage.txt' && grep -q JUDGED '$T/rcpage.txt' && grep -q 'KEPT Merged' '$T/rcpage.txt' && [ -f '$T/rcp/touched.txt' ] && [ -z \"\$(ls '$T/rcp.worktrees' 2>/dev/null)\" ]"
# --- sharing and comments on the remote page (roadmap 147): a teammate added, a thread shared, their comment, passed on; removed ---
mkdir -p "$T/shp"
SHP=$(api /api/new "{\"folder\":\"$T/shp\"}" | num id)
cat > "$T/shpage.py" <<PY
from playwright.sync_api import sync_playwright
with sync_playwright() as p:
    b = p.chromium.launch(); pg = b.new_page(viewport={"width": 420, "height": 1100})
    pg.goto("http://127.0.0.1:$PORT/?t=$TOK"); pg.wait_for_selector("#pp:not(.hide)", timeout=8000); pg.click("#pp"); pg.wait_for_selector("#ppadd", timeout=5000)
    pg.fill("#ppname", "Rin"); pg.click("#ppadd"); pg.wait_for_selector("#pplink", timeout=5000); link = pg.input_value("#pplink"); print("ADDED", pg.inner_text("#ppsaid"), "|", "Rin" in pg.inner_text("#pplist").split())
    open("$T/shp_link.txt", "w").write(link)
    pg.click("#back"); pg.wait_for_selector("[data-id='$SHP']", timeout=8000); pg.click("[data-id='$SHP']"); pg.wait_for_selector("#shrbtn", timeout=8000)
    pg.click("#shrbtn"); pg.check("[name=shrlv][value=comment]"); pg.click("#shrsave"); pg.wait_for_function("document.getElementById('conv').textContent.includes('Shared: the team can watch and comment.')", timeout=8000); print("SHARED")
    q = b.new_page(viewport={"width": 420, "height": 1100}); q.goto(link); q.wait_for_selector("[data-id='$SHP']", timeout=8000); q.click("[data-id='$SHP']"); q.wait_for_selector("#cmtbtn", timeout=8000)
    print("TEAMMATE", q.locator("#shrbtn").count(), q.locator("#cmtsend").count(), q.locator("#pp:not(.hide)").count())
    q.click("#cmtbtn"); q.fill("#cmttext", "Use port 8080, not 3000."); q.click("#cmtgo"); q.wait_for_function("document.getElementById('conv').textContent.includes('Use port 8080, not 3000.')", timeout=8000); print("COMMENTED")
    pg.wait_for_function("document.getElementById('conv').textContent.includes('Use port 8080, not 3000.')", timeout=10000); pg.click("#cmtsend"); pg.wait_for_function("document.getElementById('conv').textContent.includes('A comment from Rin')", timeout=10000); print("PASSED")
    pg.click("#back"); pg.wait_for_selector("#pp:not(.hide)", timeout=8000); pg.click("#pp"); pg.wait_for_selector("[data-pprm='Rin']", timeout=5000); pg.click("[data-pprm='Rin']"); pg.click("[data-pprm='Rin']")
    pg.wait_for_function("((document.getElementById('ppsaid')||{}).textContent||'').startsWith('Removed Rin')", timeout=5000); print("REMOVED", "Rin" in pg.inner_text("#pplist").split()); b.close()
PY
python3 "$T/shpage.py" > "$T/shpage.txt" 2>&1
RINTOK=$(sed -n 's/.*[?&]t=\([^&]*\).*/\1/p' "$T/shp_link.txt" 2>/dev/null)
ok "the remote page: People: a teammate added, their own link shown once; removed (asked twice), their link refused" "grep -q 'ADDED Added Rin. | True' '$T/shpage.txt' && grep -q 'REMOVED False' '$T/shpage.txt' && [ -n '$RINTOK' ] && [ \"\$(curl -s -o /dev/null -w '%{http_code}' -H 'Authorization: Bearer $RINTOK' http://127.0.0.1:$PORT/api/threads)\" = 401 ]"
ok "the remote page: a thread shared to comment; the teammate comments from their link (no sharing, no sending, no People); the owner passes it to the agent" "grep -q SHARED '$T/shpage.txt' && grep -q 'TEAMMATE 0 0 0' '$T/shpage.txt' && grep -q COMMENTED '$T/shpage.txt' && grep -q PASSED '$T/shpage.txt'"
# --- handoffs on the remote page (roadmap 148): one written from a thread for a teammate, read on their link, taken out ---
mkdir -p "$T/hop"
HOP=$(api /api/new "{\"folder\":\"$T/hop\"}" | num id)
api /api/send "{\"id\":$HOP,\"text\":\"hello from the handoff check\"}" >/dev/null; wait_idle "$HOP"
KAITOK=$(api /api/people/add '{"name":"Kai"}' | python3 -c "import json,sys; print(json.load(sys.stdin)['token'])")
cat > "$T/hopage.py" <<PY
from playwright.sync_api import sync_playwright
with sync_playwright() as p:
    b = p.chromium.launch(); pg = b.new_page(viewport={"width": 420, "height": 1100})
    pg.goto("http://127.0.0.1:$PORT/?t=$TOK"); pg.wait_for_selector("[data-id='$HOP']", timeout=8000); pg.click("[data-id='$HOP']"); pg.wait_for_selector("#hobtn", timeout=8000)
    pg.click("#hobtn"); pg.fill("#hofor", "Kai"); pg.click("#hogo"); pg.wait_for_function("document.getElementById('hosaid').textContent.startsWith('Being written')", timeout=5000); print("ASKED")
    pg.wait_for_function("document.getElementById('conv').textContent.includes('wrote a handoff for Kai')", timeout=20000); print("WRITTEN")
    q = b.new_page(viewport={"width": 420, "height": 1100}); q.goto("http://127.0.0.1:$PORT/?t=$KAITOK"); q.wait_for_selector("#ho:not(.hide)", timeout=8000); q.click("#ho"); q.wait_for_selector("[data-hord]", timeout=5000)
    print("LISTED", q.locator("[data-ho]").count(), q.locator("[data-horm]").count(), q.inner_text("[data-ho] p.s"))
    q.click("[data-hord]"); q.wait_for_function("document.querySelector('.md h1') && document.querySelector('.md h1').textContent.startsWith('Handoff')", timeout=5000); print("READ")
    pg.click("#back"); pg.wait_for_selector("#ho:not(.hide)", timeout=8000); pg.click("#ho"); pg.wait_for_selector("[data-horm]", timeout=5000)
    n = pg.locator("[data-ho]").count(); r = pg.locator("[data-ho]", has_text="Kai").locator("[data-horm]"); r.click(); r = pg.locator("[data-ho]", has_text="Kai").locator("[data-horm]"); r.click()
    pg.wait_for_function("((document.getElementById('hosaid2')||{}).textContent||'')==='Taken out.'", timeout=5000); print("REMOVED", n - pg.locator("[data-ho]").count()); b.close()
PY
python3 "$T/hopage.py" > "$T/hopage.txt" 2>&1
api /api/people/remove '{"name":"Kai"}' >/dev/null
ok "the remote page: a handoff written from a thread for Kai; on Kai's link: listed (From owner to Kai), read, not theirs to take out; taken out by the owner" "grep -q ASKED '$T/hopage.txt' && grep -q WRITTEN '$T/hopage.txt' && grep -q 'LISTED 1 0 From owner to Kai' '$T/hopage.txt' && grep -q READ '$T/hopage.txt' && grep -q 'REMOVED 1' '$T/hopage.txt'"
# --- rewind, undo and redo on the remote page (roadmap 149): back to before a request; a turn's files undone and redone ---
mkdir -p "$T/rwp" && (cd "$T/rwp" && git init -q && git config user.email t@t && git config user.name T && echo 'v0' > app.js && git add -A && git commit -qm init)
RWP=$(api /api/new "{\"folder\":\"$T/rwp\"}" | num id)
api /api/send "{\"id\":$RWP,\"text\":\"first page request\"}" > /dev/null; wait_idle $RWP; echo 'version A' > "$T/rwp/app.js"
api /api/send "{\"id\":$RWP,\"text\":\"second page request\"}" > /dev/null; wait_idle $RWP; echo 'version B' > "$T/rwp/app.js"
mkdir -p "$T/udp" && (cd "$T/udp" && git init -q && git config user.email t@t && git config user.name T && echo 'v0' > app.js && git add -A && git commit -qm init)
UDP=$(api /api/new "{\"folder\":\"$T/udp\"}" | num id)
api /api/send "{\"id\":$UDP,\"text\":\"change the app\"}" > /dev/null; wait_idle $UDP; echo 'changed' > "$T/udp/app.js"
cat > "$T/rwpage.py" <<PY
from playwright.sync_api import sync_playwright
with sync_playwright() as p:
    b = p.chromium.launch(); pg = b.new_page(viewport={"width": 420, "height": 1100})
    pg.goto("http://127.0.0.1:$PORT/?t=$TOK"); pg.wait_for_selector("[data-id='$RWP']", timeout=8000); pg.click("[data-id='$RWP']")
    try: pg.wait_for_selector("#rwbtn", timeout=8000)
    except Exception: print("MODEBOX", pg.evaluate("[...document.querySelectorAll('#modebox button')].map(b=>b.id).join(' ')")); raise
    pg.click("#rwbtn"); pg.wait_for_selector("[data-rwe]", timeout=5000); print("LISTED", " | ".join(pg.locator("[data-rwe]").all_inner_texts()))
    pg.click("[data-rwe] >> text=second page request"); pg.wait_for_selector("#rwgo", timeout=12000); print("WORDS", pg.inner_text("#rwwords"))
    pg.click("#rwgo"); pg.wait_for_function("document.getElementById('title').textContent.startsWith('Rewound')", timeout=8000); print("REWOUND", pg.input_value("#box"))
    open("$T/rwp_after.txt", "w").write(open("$T/rwp/app.js").read())
    pg.click("#back"); pg.wait_for_selector("[data-id='$UDP']", timeout=8000); pg.click("[data-id='$UDP']"); pg.wait_for_selector("#undobtn", timeout=8000); print("REDO BEFORE", pg.locator("#redobtn").count())
    pg.click("#undobtn"); pg.click("#undobtn"); pg.wait_for_selector("#redobtn", timeout=8000); open("$T/udp_undone.txt", "w").write(open("$T/udp/app.js").read()); print("UNDONE")
    pg.click("#redobtn"); pg.wait_for_function("!document.getElementById('redobtn')", timeout=8000); open("$T/udp_redone.txt", "w").write(open("$T/udp/app.js").read()); print("REDONE"); b.close()
PY
python3 "$T/rwpage.py" > "$T/rwpage.txt" 2>&1
ok "the remote page: rewind: your requests, newest first; what happens to the files said; a new thread, the request back in the box, the files as they were" "grep -q 'LISTED second page request | first page request' '$T/rwpage.txt' && grep -q \"WORDS The folder's files go back to how they were then.\" '$T/rwpage.txt' && grep -q 'REWOUND second page request' '$T/rwpage.txt' && [ \"\$(cat '$T/rwp_after.txt')\" = 'version A' ]"
ok "the remote page: the last turn's files undone (asked twice), then redone; Redo only after an undo" "grep -q 'REDO BEFORE 0' '$T/rwpage.txt' && grep -q UNDONE '$T/rwpage.txt' && grep -q REDONE '$T/rwpage.txt' && [ \"\$(cat '$T/udp_undone.txt')\" = 'v0' ] && [ \"\$(cat '$T/udp_redone.txt')\" = 'changed' ] && said $UDP 'Undone: files are back' && said $UDP 'Redone: files are back'"
# --- the spec, project memory and worktrees on the remote page (roadmap 150) ---
mkdir -p "$T/smp" && (cd "$T/smp" && git init -q -b main && git config user.email t@t && git config user.name T && printf 'fake_*\n' > .gitignore && echo v0 > a.txt && git add -A && git commit -qm init)
SMA=$(api /api/new "{\"folder\":\"$T/smp\"}" | num id); api /api/send "{\"id\":$SMA,\"text\":\"tidy the readme\"}" > /dev/null; wait_idle "$SMA"
SMB=$(api /api/new "{\"folder\":\"$T/smp\"}" | num id)
WM=$(api /api/new "{\"folder\":\"$T/smp\",\"worktree\":\"merge me\"}" | num id); WMF=$(api "/api/thread?id=$WM" | num folder)
(cd "$WMF" && echo merged > m.txt && git add m.txt && git -c user.email=t@t -c user.name=T commit -qm "Add m")
WX=$(api /api/new "{\"folder\":\"$T/smp\",\"worktree\":\"throw away\"}" | num id); WXF=$(api "/api/thread?id=$WX" | num folder)
cat > "$T/smpage.py" <<PY
import json, time, urllib.request
from playwright.sync_api import sync_playwright
def idle(i):
    for _ in range(80):
        rq = urllib.request.Request("http://127.0.0.1:$PORT/api/thread?id=%d" % i, headers={"Authorization": "Bearer $TOK"})
        if not json.load(urllib.request.urlopen(rq))["busy"]: return
        time.sleep(0.25)
conv = "document.getElementById('conv').textContent"
with sync_playwright() as p:
    b = p.chromium.launch(); pg = b.new_page(viewport={"width": 420, "height": 1100})
    pg.goto("http://127.0.0.1:$PORT/?t=$TOK"); pg.wait_for_selector("[data-id='$SMB']", timeout=8000); pg.click("[data-id='$SMB']"); pg.wait_for_selector("#specbtn", timeout=8000)
    print("NOWT", pg.locator("#wtmerge").count())
    pg.click("#specbtn"); pg.wait_for_selector("#spmake", timeout=5000); pg.click("#spmake"); pg.wait_for_selector("#spnext", timeout=5000); print("SPEC", pg.inner_text("#spprog"))
    pg.click("#spnext"); pg.wait_for_function(conv + ".includes('Work on the next item of the project spec')", timeout=10000); idle($SMB); print("NEXT")
    pg.click("#membtn"); pg.fill("#mmq", "tidy the readme"); pg.click("#mmgo"); pg.wait_for_selector("[data-mmg]", timeout=8000); print("FOUND", pg.inner_text("#mmres").split("\n")[0])
    pg.click("[data-mmg]"); pg.wait_for_function(conv + ".includes('For context: an earlier thread in this project')", timeout=10000); idle($SMB); print("GIVEN")
    pg.click("#back"); pg.wait_for_selector("[data-id='$WM']", timeout=8000); pg.click("[data-id='$WM']"); pg.wait_for_selector("#wtmerge", timeout=8000); pg.click("#wtmerge"); pg.click("#wtmerge")
    pg.wait_for_function(conv + ".includes('The worktree and its branch are removed')", timeout=10000); print("MERGED")
    pg.click("#back"); pg.wait_for_selector("[data-id='$WX']", timeout=8000); pg.click("[data-id='$WX']"); pg.wait_for_selector("#wtdiscard", timeout=8000); pg.click("#wtdiscard"); pg.click("#wtdiscard")
    pg.wait_for_function(conv + ".includes('Discarded: the worktree and its branch are deleted.')", timeout=10000); print("DISCARDED"); b.close()
PY
python3 "$T/smpage.py" > "$T/smpage.txt" 2>&1
ok "the remote page: the spec: SPEC.md made, its progress, its next item sent" "grep -q 'NOWT 0' '$T/smpage.txt' && grep -q 'SPEC SPEC.md: 0 of 2 done. Next: The first thing it must do' '$T/smpage.txt' && grep -q NEXT '$T/smpage.txt' && [ -f '$T/smp/SPEC.md' ]"
ok "the remote page: the project's past threads searched; what one found given to the agent" "grep -q 'FOUND 1. tidy the readme' '$T/smpage.txt' && grep -q GIVEN '$T/smpage.txt'"
ok "the remote page: a worktree merged into the main copy (asked twice), another discarded" "grep -q MERGED '$T/smpage.txt' && grep -q DISCARDED '$T/smpage.txt' && [ \"\$(cat '$T/smp/m.txt' 2>/dev/null)\" = merged ] && [ ! -d '$WXF' ] && [ ! -d '$WMF' ]"
# --- plugins on the remote page (roadmap 151): listed, loaded again, trust asked and given, the output in the thread ---
mkdir -p "$T/data/plugins/pager" "$T/data/plugins/pagerbroken" "$T/plp"
printf '{"name":"Pager","version":"2.1","commands":[\n {"title":"Say it ran","run":"echo page-plugin-ran","when":"thread"},\n {"title":"Say it again","run":"echo page-plugin-second","when":"thread"}]}\n' > "$T/data/plugins/pager/plugin.json"
echo '{"name": "PagerBroken", "commands": [' > "$T/data/plugins/pagerbroken/plugin.json"
PLP=$(api /api/new "{\"folder\":\"$T/plp\"}" | num id)
cat > "$T/plpage.py" <<PY
from playwright.sync_api import sync_playwright
conv = "document.getElementById('conv').textContent"
with sync_playwright() as p:
    b = p.chromium.launch(); pg = b.new_page(viewport={"width": 420, "height": 1300})
    pg.goto("http://127.0.0.1:$PORT/?t=$TOK"); pg.wait_for_selector("[data-id='$PLP']", timeout=8000); pg.click("[data-id='$PLP']"); pg.wait_for_selector("#plugbtn", timeout=8000)
    pg.click("#plugbtn"); pg.wait_for_selector("#plreload", timeout=5000); pg.click("#plreload"); pg.wait_for_function("document.getElementById('plsaid').textContent==='Loaded again.'", timeout=5000)
    box = pg.inner_text("#plbox"); print("LISTED", "Pager 2.1 · not trusted yet" in box, "Not loaded:" in box)
    pg.click("[data-plr='Pager'][data-plk='0']"); pg.wait_for_selector("#pltrust", timeout=5000); print("ASKED", "It runs this on the computer running c3code-server" in pg.inner_text("#pltrust"))
    pg.click("#plyes"); pg.wait_for_function(conv + ".includes('page-plugin-ran')", timeout=10000); print("RAN")
    pg.click("[data-plr='Pager'][data-plk='1']"); pg.wait_for_function(conv + ".includes('page-plugin-second')", timeout=10000); print("AGAIN", pg.locator("#pltrust").count()); b.close()
PY
python3 "$T/plpage.py" > "$T/plpage.txt" 2>&1
ok "the remote page: plugins: loaded again, listed (a broken one with why); the first run asks the owner's trust, then runs, its output in the thread; the next runs without asking" "grep -q 'LISTED True True' '$T/plpage.txt' && grep -q 'ASKED True' '$T/plpage.txt' && grep -q RAN '$T/plpage.txt' && grep -q 'AGAIN 0' '$T/plpage.txt'"
# --- agent teams on the remote page (roadmap 152): planned by the planner, started, both tasks merged, discarded ---
api /api/team/discard '{}' >/dev/null
kill -TERM $SPID; wait $SPID 2>/dev/null
mkdir -p "$T/tmp_team"; (cd "$T/tmp_team" && git init -q -b main && git config user.name t && git config user.email t@t && printf 'fake_*\n' > .gitignore && echo start > README.md && git add -A && git commit -qm init)
printf 'The plan:\n\n## core: Write the core\nagent: claude\nafter: -\nWrite it.\n\n## tests: Test the core\nagent: codex\nafter: core\nTest it.\n' > "$T/tmp_plan.txt"
export FAKE_WRITE=1 FAKE_REPLY_FILE="$T/tmp_plan.txt"; start; unset FAKE_WRITE FAKE_REPLY_FILE
cat > "$T/tmpage.py" <<PY
from playwright.sync_api import sync_playwright
conv = "document.getElementById('conv').textContent"
with sync_playwright() as p:
    b = p.chromium.launch(); pg = b.new_page(viewport={"width": 420, "height": 1400})
    pg.goto("http://127.0.0.1:$PORT/?t=$TOK"); pg.wait_for_selector("#tm:not(.hide)", timeout=8000); pg.click("#tm"); pg.wait_for_selector("#tmplanbtn", timeout=5000)
    pg.fill("#tmgoal", "Split the page work"); pg.fill("#tmfolder", "$T/tmp_team"); pg.click("#tmplanbtn")
    pg.wait_for_selector("#tmplan", timeout=20000); print("PLANNED", pg.input_value("#tmplan").split("\n")[0])
    pg.fill("#tmpar", "1"); pg.click("#tmstart")
    pg.wait_for_function("document.getElementById('tmstatus') && document.getElementById('tmstatus').textContent.startsWith('finished')", timeout=60000)
    print("FINISHED", pg.inner_text("#tmstatus")); print("TASKS", " | ".join(pg.locator("#tmbox .lpr span").all_inner_texts()))
    pg.click("#tmdiscard"); pg.click("#tmdiscard"); pg.wait_for_selector("#tmplanbtn", timeout=8000); print("DISCARDED"); b.close()
PY
python3 "$T/tmpage.py" > "$T/tmpage.txt" 2>&1
ok "the remote page: an agent team: the goal planned by the planner, the plan read, started one at a time; both tasks done and merged; discarded (asked twice)" "grep -q 'PLANNED ## core: Write the core' '$T/tmpage.txt' && grep -q 'FINISHED finished · Merged c3/team-split-the-page-work into main. 2 of 2 tasks landed.' '$T/tmpage.txt' && grep -q 'core: Write the core · claude · done | tests: Test the core · codex · after core · done' '$T/tmpage.txt' && grep -q DISCARDED '$T/tmpage.txt' && (cd '$T/tmp_team' && git log --format=%s | grep -q 'Test the core')"
# --- trace settings on the remote page (roadmap 153): content on; a collector and its test; a project's own and back; Jaeger checked ---
api /api/traces > "$T/tx_before.json"; api /api/trace_export > "$T/txe_before.json"
cat > "$T/txpage.py" <<PY
from playwright.sync_api import sync_playwright
said = "((document.getElementById('txsaid')||{}).textContent||'')"
with sync_playwright() as p:
    b = p.chromium.launch(); pg = b.new_page(viewport={"width": 420, "height": 1600})
    pg.goto("http://127.0.0.1:$PORT/?t=$TOK"); pg.wait_for_selector("#tr:not(.hide)", timeout=8000); pg.click("#tr"); pg.wait_for_selector("#txset", timeout=8000); pg.click("#txset"); pg.wait_for_selector("#txbox", timeout=5000)
    pg.check("#txrec"); pg.check("#txcon"); pg.click("#txrsave"); pg.wait_for_function(said + ".startsWith('Saved: from each')", timeout=5000); print("CONTENT")
    pg.select_option("#txkind", "collector"); print("FIELDS", pg.locator("#txurl:not(.hide)").count(), pg.locator("#txpk.hide").count(), pg.locator("#txkey.hide").count())
    pg.fill("#txurl", "http://127.0.0.1:38890/"); pg.fill("#txhead", "x-team: page"); pg.click("#txsave"); pg.wait_for_function(said + ".startsWith('Saved: traces go there')", timeout=5000); print("WHERE", pg.inner_text("#txwhere"))
    pg.click("#txtest"); pg.wait_for_function("document.getElementById('txtestsaid').textContent && document.getElementById('txtestsaid').textContent!=='Sending…'", timeout=15000); print("TESTED", len(pg.inner_text("#txtestsaid")) > 10)
    pg.fill("#txfor", "$T/txpg"); pg.click("#txforgo"); pg.wait_for_function("document.getElementById('txwhere').textContent.includes('(as for everything)')", timeout=5000)
    pg.select_option("#txkind", "off"); pg.click("#txsave"); pg.wait_for_function("document.getElementById('txwhere').textContent.includes('(its own)')", timeout=5000); print("OWN", pg.inner_text("#txwhere"))
    pg.click("#txinherit"); pg.wait_for_function("document.getElementById('txwhere').textContent.includes('(as for everything)')", timeout=5000); print("INHERIT")
    pg.fill("#txlujaeger", "http://127.0.0.1:38890"); pg.click("[data-txck='jaeger']"); pg.wait_for_function("document.getElementById('txlsjaeger').textContent && document.getElementById('txlsjaeger').textContent!=='Checking…'", timeout=15000); print("JAEGER", len(pg.inner_text("#txlsjaeger")) > 10); b.close()
PY
mkdir -p "$T/txpg"; python3 "$T/txpage.py" > "$T/txpage.txt" 2>&1
ok "the remote page: trace settings: prompts and replies recorded; a collector for everything (its fields only), its test said; a project's own setting, then as for everything; Jaeger checked" "grep -q CONTENT '$T/txpage.txt' && grep -q 'FIELDS 1 1 1' '$T/txpage.txt' && grep -q 'WHERE Now: the collector at http://127.0.0.1:38890' '$T/txpage.txt' && grep -q 'TESTED True' '$T/txpage.txt' && grep -q 'OWN Now: .* (its own)' '$T/txpage.txt' && grep -q INHERIT '$T/txpage.txt' && grep -q 'JAEGER True' '$T/txpage.txt' && api /api/traces | grep -q '\"content\":true' && api /api/trace_export | grep -q 'x-team: page'"
python3 - "$T/tx_before.json" "$T/txe_before.json" > "$T/tx_restore.sh" <<'PY'
import json, sys
r = json.load(open(sys.argv[1])); x = json.load(open(sys.argv[2]))["all"]
print("api /api/traces '%s' >/dev/null" % json.dumps({"record": r["record"], "content": r["content"]}))
keep = {k: x[k] for k in ("kind", "region", "url", "public_key", "project", "headers") if k in x}
print("api /api/trace_export '%s' >/dev/null" % json.dumps(keep))
PY
. "$T/tx_restore.sh"
# --- local models on the remote page (roadmap 154): a stand-in Ollama added, its models, a thread on one and back, removed ---
LMPORT=$((PORT + 41))
python3 -c "
import http.server, json
class H(http.server.BaseHTTPRequestHandler):
    def do_GET(self):
        b = json.dumps({'models': [{'name': 'page-coder:7b'}, {'name': 'page-chat:3b'}]}).encode() if self.path == '/api/tags' else b'{}'
        self.send_response(200); self.send_header('Content-Length', str(len(b))); self.end_headers(); self.wfile.write(b)
    def log_message(self, *a): pass
http.server.HTTPServer(('127.0.0.1', $LMPORT), H).serve_forever()" > /dev/null 2>&1 &
LMPID=$!
sleep 0.8
mkdir -p "$T/lmpg"; LMT=$(api /api/new "{\"folder\":\"$T/lmpg\"}" | num id)
cat > "$T/lmpage.py" <<PY
from playwright.sync_api import sync_playwright
said = "((document.getElementById('lmsaid')||{}).textContent||'')"
conv = "document.getElementById('conv').textContent"
with sync_playwright() as p:
    b = p.chromium.launch(); pg = b.new_page(viewport={"width": 420, "height": 1400})
    pg.goto("http://127.0.0.1:$PORT/?t=$TOK"); pg.wait_for_selector("#lm:not(.hide)", timeout=8000); pg.click("#lm"); pg.wait_for_selector("#lmadd", timeout=10000)
    pg.fill("#lmname", "pagebox"); pg.select_option("#lmkind", "ollama"); pg.fill("#lmurl", "http://127.0.0.1:$LMPORT"); pg.click("#lmadd"); pg.wait_for_function(said + "==='Added pagebox.'", timeout=10000)
    print("ADDED", pg.inner_text("[data-lm='pagebox']").replace("\n", " | "))
    pg.click("#back"); pg.wait_for_selector("[data-id='$LMT']", timeout=8000); pg.click("[data-id='$LMT']"); pg.wait_for_selector("#lmubtn", timeout=8000)
    pg.click("#lmubtn"); pg.wait_for_selector("[data-lmu='pagebox'][data-lmm='page-coder:7b']", timeout=10000); pg.click("[data-lmu='pagebox'][data-lmm='page-coder:7b']")
    pg.wait_for_function(conv + ".includes('now uses page-coder:7b on pagebox')", timeout=8000); print("ON")
    pg.click("#lmubtn"); pg.wait_for_selector("#lmback", timeout=10000); print("NOW", pg.inner_text("#lmubox p.s").split(".")[0]); pg.click("#lmback")
    pg.wait_for_function(conv + ".includes(\"now uses the agent's own default model\")", timeout=8000); print("BACK")
    pg.click("#back"); pg.wait_for_selector("#lm:not(.hide)", timeout=8000); pg.click("#lm"); pg.wait_for_selector("[data-lmrm='pagebox']", timeout=10000); pg.click("[data-lmrm='pagebox']"); pg.click("[data-lmrm='pagebox']")
    pg.wait_for_function(said + "==='Removed pagebox.'", timeout=10000); print("REMOVED", pg.locator("[data-lm='pagebox']").count()); b.close()
PY
python3 "$T/lmpage.py" > "$T/lmpage.txt" 2>&1
kill $LMPID 2>/dev/null; wait $LMPID 2>/dev/null
ok "the remote page: local models: a stand-in Ollama added (on this network, running, its models); a thread put on one and back on its agent's own; removed (asked twice)" "grep -q 'ADDED pagebox · Ollama | http://127.0.0.1:$LMPORT · on this network · running .*page-coder:7b, page-chat:3b' '$T/lmpage.txt' && grep -q ON '$T/lmpage.txt' && grep -q 'NOW Now: page-coder:7b on pagebox' '$T/lmpage.txt' && grep -q BACK '$T/lmpage.txt' && grep -q 'REMOVED 0' '$T/lmpage.txt'"
# --- team packs on the remote page (roadmap 155): fetched, read, added; its rules in a project; a newer version; removed ---
mkdir -p "$T/pgpack" "$T/pgpackp" && (cd "$T/pgpack" && git init -q -b main && git config user.email t@t && git config user.name T \
  && printf '{"name":"Pagepack","version":"1.0.0","description":"How the page team works"}' > pack.json && printf -- '- Name things plainly.\n' > AGENTS.md && git add -A && git commit -qm v1)
(cd "$T/pgpackp" && git init -q)
PKP=$(api /api/new "{\"folder\":\"$T/pgpackp\"}" | num id)
cat > "$T/pkpage.py" <<PY
import subprocess
from playwright.sync_api import sync_playwright
said = "((document.getElementById('pksaid')||{}).textContent||'')"
with sync_playwright() as p:
    b = p.chromium.launch(); pg = b.new_page(viewport={"width": 420, "height": 1400})
    pg.goto("http://127.0.0.1:$PORT/?t=$TOK"); pg.wait_for_selector("#pk:not(.hide)", timeout=8000); pg.click("#pk"); pg.wait_for_selector("#pkfetch", timeout=8000)
    pg.fill("#pksrc", "$T/pgpack"); pg.click("#pkfetch"); pg.wait_for_selector("#pkwait", timeout=15000); print("FETCHED", pg.inner_text("#pkbrings"), "|", "How the page team works" in pg.inner_text("#pkwait"))
    pg.click("#pkyes"); pg.wait_for_function(said + ".startsWith('Team pack added: Pagepack 1.0.0')", timeout=8000); print("ADDED")
    pg.click("#back"); pg.wait_for_selector("[data-id='$PKP']", timeout=8000); pg.click("[data-id='$PKP']"); pg.wait_for_selector("#pkrbtn", timeout=8000); pg.click("#pkrbtn")
    pg.wait_for_function("document.getElementById('conv').textContent.includes('Pagepack team pack' + String.fromCharCode(39) + 's rules are in this project')", timeout=8000); print("RULES")
    subprocess.run("cd '$T/pgpack' && printf '{\"name\":\"Pagepack\",\"version\":\"1.1.0\"}' > pack.json && git commit -qam v1.1", shell=True)
    pg.click("#back"); pg.wait_for_selector("#pk:not(.hide)", timeout=8000); pg.click("#pk"); pg.wait_for_selector("#pkupd", timeout=8000); pg.click("#pkupd")
    pg.wait_for_function("document.getElementById('pkmsg') && document.getElementById('pkmsg').textContent.includes('Pagepack 1.0.0 → 1.1.0')", timeout=20000); print("UPDATED", pg.locator("[data-pk='Pagepack']").inner_text().split("\n")[0])
    r = pg.locator("[data-pkrm='Pagepack']"); r.click(); r = pg.locator("[data-pkrm='Pagepack']"); r.click()
    pg.wait_for_function(said + "==='Team pack removed: Pagepack.'", timeout=8000); print("REMOVED", pg.locator("[data-pk='Pagepack']").count()); b.close()
PY
python3 "$T/pkpage.py" > "$T/pkpage.txt" 2>&1
ok "the remote page: team packs: fetched, what it brings and its description read, added; its rules in a thread's project; a newer version found and applied; removed (asked twice)" "grep -q \"FETCHED Pagepack 1.0.0 brings: the team's rules (AGENTS.md). | True\" '$T/pkpage.txt' && grep -q ADDED '$T/pkpage.txt' && grep -q RULES '$T/pkpage.txt' && grep -q 'UPDATED Pagepack 1.1.0' '$T/pkpage.txt' && grep -q 'REMOVED 0' '$T/pkpage.txt' && ! grep -q 'Name things plainly' '$T/pgpackp/AGENTS.md' 2>/dev/null"
# --- plain language on the remote page (roadmap 156): a thread's level and back; the project's; a reply checked; a trial; hand back ---
mkdir -p "$T/pgplain" && (cd "$T/pgplain" && git init -q -b main && git config user.email t@t && git config user.name T && echo app > app.txt && git add -A && git commit -qm one)
PLP=$(api /api/new "{\"folder\":\"$T/pgplain\"}" | num id)
api /api/send "{\"id\":$PLP,\"text\":\"plain page first message\"}" >/dev/null; wait_idle $PLP >/dev/null
cat > "$T/plpage.py" <<PY
from playwright.sync_api import sync_playwright
said = "((document.getElementById('plsaid')||{}).textContent||'')"
now = "((document.getElementById('plnow')||{}).textContent||'')"
with sync_playwright() as p:
    b = p.chromium.launch(); pg = b.new_page(viewport={"width": 420, "height": 1600})
    pg.goto("http://127.0.0.1:$PORT/?t=$TOK"); pg.wait_for_selector("[data-id='$PLP']", timeout=8000); pg.click("[data-id='$PLP']"); pg.wait_for_selector("#plbtn", timeout=8000); pg.click("#plbtn")
    pg.wait_for_selector("#plnow", timeout=8000); print("START", pg.inner_text("#plnow"))
    pg.click("[data-plt='strict']"); pg.wait_for_function(now + ".includes('strict') && " + now + ".includes('own')", timeout=8000); print("THREAD", pg.inner_text("#plsaid"))
    pg.click("[data-plt='project']"); pg.wait_for_function(now + ".includes('as the project')", timeout=8000); print("BACK", pg.inner_text("#plnow").split(" — ")[0])
    pg.click("[data-plp='standard']"); pg.wait_for_function(said + ".includes('language.json')", timeout=8000); print("PROJECT", pg.inner_text("#plnow").split(" — ")[0])
    pg.click("#plchk")
    try: pg.wait_for_selector("#plscore", timeout=8000)
    except Exception: print("NOSCORE", pg.evaluate(said), "|", pg.evaluate("(document.getElementById('ctxbox')||{}).innerHTML||''")[:600]); raise
    print("CHECKED", pg.inner_text("#plscore"))
    pg.click("#plhb"); pg.wait_for_function(said + ".startsWith('The worst sentences go back')", timeout=8000); print("HANDBACK on")
    pg.click("#plhb"); pg.wait_for_function(said + "==='Nothing is handed back.'", timeout=8000); print("HANDBACK off")
    pg.click("#pltry"); pg.fill("#pltask", "make the page trial port configurable"); pg.select_option("#pllv", "light"); pg.click("#plgo")
    pg.wait_for_selector("#plrep", timeout=60000); print("TRIAL", pg.locator("[data-plo]").count(), "| without the mode | with it (light) |" in pg.inner_text("#plrep"))
    pg.locator("[data-plo]").nth(1).click(); pg.wait_for_function("document.getElementById('title').textContent.startsWith('Plain trial')", timeout=8000); print("OPENED", pg.inner_text("#title")[:30]); b.close()
PY
python3 "$T/plpage.py" > "$T/plpage.txt" 2>&1
ok "the remote page: plain language: a thread's level set and back to its project's; the project's set; the last reply checked; hand back turned on and off; a trial started, its report, its threads" "grep -q 'START In force: off (as the project)' '$T/plpage.txt' && grep -q 'THREAD Plain-language mode for this thread: strict' '$T/plpage.txt' && grep -q 'BACK In force: off (as the project)' '$T/plpage.txt' && grep -q 'PROJECT In force: standard (as the project)' '$T/plpage.txt' && grep -q '\"plain\": \"standard\"' '$T/pgplain/.c3code/language.json' && grep -q 'CHECKED .*% plain at standard' '$T/plpage.txt' && grep -q 'HANDBACK off' '$T/plpage.txt' && api /api/plain/settings | grep -q '\"handback\":false' && grep -q 'TRIAL 2 True' '$T/plpage.txt' && grep -q 'OPENED Plain trial' '$T/plpage.txt'"
# --- the outline and taking over on the remote page (roadmap 157): an outline read; a desktop's thread continued here; a folder that isn't there ---
mkdir -p "$T/pgto"
OLT=$(api /api/new "{\"folder\":\"$T/pgto\"}" | num id)
api /api/send "{\"id\":$OLT,\"text\":\"outline page request\"}" >/dev/null; wait_idle $OLT >/dev/null
TOM=$(api /api/mirror/new '{"title":"Desk page thread","folder":"C:\\\\deskproj","agent":"codex"}' | num id)
api /api/mirror/push "{\"id\":$TOM,\"markdown\":\"**You**\\n\\nrename the page helper\\n\\nOK, renaming it.\",\"busy\":false}" > /dev/null
cat > "$T/topage.py" <<PY
from playwright.sync_api import sync_playwright
with sync_playwright() as p:
    b = p.chromium.launch(); pg = b.new_page(viewport={"width": 420, "height": 1400})
    pg.goto("http://127.0.0.1:$PORT/?t=$TOK"); pg.wait_for_selector("[data-id='$OLT']", timeout=8000); pg.click("[data-id='$OLT']"); pg.wait_for_selector("#olbtn", timeout=8000)
    print("NOTO", pg.locator("#tobtn").count(), pg.locator("#plbtn").count()); pg.click("#olbtn"); pg.wait_for_selector("#olmd", timeout=8000); print("OUTLINE", "outline page request" in pg.inner_text("#olmd")); pg.click("#olx")
    pg.click("#back"); pg.wait_for_selector("[data-id='$TOM']", timeout=8000); pg.click("[data-id='$TOM']"); pg.wait_for_selector("#tobtn", timeout=8000); print("MIRROR", pg.locator("#plbtn").count()); pg.click("#tobtn")
    print("AGENT", pg.input_value("#toagent")); pg.fill("#tofolder", "$T/nowhere"); pg.click("#togo"); pg.wait_for_function("document.getElementById('tosaid').textContent.startsWith('Where?')", timeout=8000); print("REFUSED")
    pg.fill("#tofolder", "$T/pgto"); pg.click("#togo"); pg.wait_for_function("document.getElementById('title').textContent==='Desk page thread' && !document.getElementById('tobtn') && !!document.getElementById('olbtn')", timeout=8000); print("TAKEN"); b.close()
PY
python3 "$T/topage.py" > "$T/topage.txt" 2>&1
TON=$(api /api/threads | python3 -c "import json,sys; T=[t for t in json.load(sys.stdin) if t['title']=='Desk page thread' and t['id']!=$TOM]; print(T[0]['id'] if T else 0)")
wait_idle $TON >/dev/null
ok "the remote page: a thread's outline; a desktop's thread continued here (its agent offered; a folder that isn't there refused), the new thread opened with what happened so far, the desktop told" "grep -q 'NOTO 0 1' '$T/topage.txt' && grep -q 'OUTLINE True' '$T/topage.txt' && grep -q 'MIRROR 0' '$T/topage.txt' && grep -q 'AGENT codex' '$T/topage.txt' && grep -q REFUSED '$T/topage.txt' && grep -q TAKEN '$T/topage.txt' && [ $TON -gt 0 ] && api '/api/thread?id=$TON' | grep -q 'rename the page helper' && api '/api/mirror/pull?id=$TOM' | grep -q '\"takeover\":{\"who\":'"
# --- a goal's checkpoints and the agents' limits on the remote page (roadmap 158): the list; back to checkpoint 1; a limit warned of on the home ---
kill -TERM $SPID; wait $SPID 2>/dev/null
mkdir -p "$T/pggoal/.c3code"; (cd "$T/pggoal" && git init -q -b main && git config user.name t && git config user.email t@t && printf 'fake_*\n' > .gitignore && printf '{"checks":[{"name":"two-turns","run":"test $(ls work_claude_*.txt | wc -l) -ge 2"}]}\n' > .c3code/done.json && git add -A && git commit -qm init)
printf 'Worked on it.\nPROGRESS: wrote a part of the page importer\nMILESTONE: a page part works\nGOAL DONE\n' > "$T/pggoal_reply.txt"
export FAKE_WRITE=1 FAKE_REPLY_FILE="$T/pggoal_reply.txt" FAKE_LIMIT=warning; start; unset FAKE_WRITE FAKE_REPLY_FILE FAKE_LIMIT
PGB=$(api /api/new "{\"folder\":\"$T/pggoal\"}" | num id)
PGL=$(api /api/loops "{\"id\":$PGB,\"kind\":\"goal\",\"name\":\"Page importer\",\"goal\":\"Make the page importer work\"}" | num id)
for i in $(seq 1 120); do api /api/loops | python3 -c "import json,sys; sys.exit(0 if [l for l in json.load(sys.stdin)['loops'] if l['id']==$PGL and l['state']=='done'] else 1)" && break; sleep 0.25; done
api /api/loops > "$T/pggoal.json"
PGT=$(python3 -c "import json; print([l['thread'] for l in json.load(open('$T/pggoal.json'))['loops'] if l['id']==$PGL][0])")
ok "a goal's checkpoints listed: each one's number, turn, commit, checks and what it was" "python3 -c \"import json,sys; g=[l for l in json.load(open('$T/pggoal.json'))['loops'] if l['id']==$PGL][0]['goal']; c=g['checkpoint_list']; sys.exit(0 if g['checkpoints']==2 and [x['n'] for x in c]==[1,2] and [x['turn'] for x in c]==[1,2] and all(len(x['sha'])>=7 for x in c) and c[1]['passed']==1 and c[1]['total']==1 else 1)\""
cat > "$T/gcpage.py" <<PY
from playwright.sync_api import sync_playwright
with sync_playwright() as p:
    b = p.chromium.launch(); pg = b.new_page(viewport={"width": 420, "height": 1600})
    pg.goto("http://127.0.0.1:$PORT/?t=$TOK"); pg.wait_for_selector("#limits", timeout=8000); print("LIMITS", pg.inner_text("#limits").replace("\n", " | "))
    pg.evaluate("open_($PGT)"); pg.wait_for_selector("#loopsbtn", timeout=8000); pg.click("#loopsbtn"); pg.wait_for_selector("[data-lpcp='$PGL'][data-lpk='1']", timeout=8000)
    print("LIST", pg.locator("[data-lpcp='$PGL']").count())
    k = pg.locator("[data-lpcp='$PGL'][data-lpk='1']"); k.click(); print("ASK", k.inner_text()); k.click()
    pg.wait_for_function("document.querySelectorAll(\"[data-lpcp='$PGL']\").length === 1", timeout=8000); print("BACK", pg.locator("[data-lpcp='$PGL']").count())
    pg.wait_for_function("document.getElementById('conv').textContent.includes('Back at checkpoint 1')", timeout=8000); print("SAID"); b.close()
PY
python3 "$T/gcpage.py" > "$T/gcpage.txt" 2>&1
ok "the remote page: a goal's checkpoints, one gone back to (asked twice), its thread says so; a limit warned of on the home" "grep -q 'LIMITS Usage limits .*Claude has used 86% of its 5-hour limit' '$T/gcpage.txt' && grep -q 'LIST 2' '$T/gcpage.txt' && grep -q 'ASK Go back to checkpoint 1? What came after it is dropped.' '$T/gcpage.txt' && grep -q 'BACK 1' '$T/gcpage.txt' && grep -q SAID '$T/gcpage.txt' && api /api/loops | python3 -c \"import json,sys; g=[l for l in json.load(sys.stdin)['loops'] if l['id']==$PGL][0]['goal']; sys.exit(0 if g['checkpoints']==1 else 1)\""
# --- another account's conversation (roadmap 163): Claude Code stops before going on with it; said; sent again, gone on with ---
mkdir -p "$T/acct"
ACT=$(api /api/new "{\"folder\":\"$T/acct\"}" | num id)
api /api/send "{\"id\":$ACT,\"text\":\"account first\"}" >/dev/null; wait_idle $ACT >/dev/null
kill -TERM $SPID; wait $SPID 2>/dev/null
echo account_switch > "$T/acct/fake_startup_failure"; : > "$T/acct/fake_claude_args.txt"
start
api /api/send "{\"id\":$ACT,\"text\":\"account second\"}" >/dev/null; wait_idle $ACT >/dev/null
ok "another account's conversation: Claude Code didn't start, its words and what to do said" "said $ACT 'started with another account' && said $ACT 'Send again to go on with it under this account' && grep -q -- '--resume' '$T/acct/fake_claude_args.txt' && ! grep -q -- '--allow-account-switch' '$T/acct/fake_claude_args.txt'"
api /api/send "{\"id\":$ACT,\"text\":\"account third\"}" >/dev/null; wait_idle $ACT >/dev/null
NSW=$(grep -c -- '--allow-account-switch' "$T/acct/fake_claude_args.txt")
kill -TERM $SPID; wait $SPID 2>/dev/null; rm -f "$T/acct/fake_startup_failure"; start
api /api/send "{\"id\":$ACT,\"text\":\"account fourth\"}" >/dev/null; wait_idle $ACT >/dev/null
ok "sent again: gone on with it under this account (--allow-account-switch), and only that once" "grep -q -- '--resume .* --allow-account-switch' '$T/acct/fake_claude_args.txt' && [ $NSW -ge 1 ] && [ \$(grep -c -- '--allow-account-switch' '$T/acct/fake_claude_args.txt') = $NSW ] && api '/api/thread?id=$ACT' | python3 -c \"import json,sys; j=json.load(sys.stdin); m=j['markdown']; sys.exit(0 if j['busy'] is False and m.count('Done in') >= 3 and 'account fourth' in m else 1)\""
# --- every request of the wrong shape (roadmap 164): each API call given bodies and queries it doesn't expect, broken requests before any token; the server still answers after each (last: it leaves the data folder as the calls left it) ---
mkdir -p "$T/probe"   # (its own: earlier blocks remove theirs)
PRT=$(api /api/new "{\"folder\":\"$T/probe\"}" | num id)
python3 tests/server/probe_api.py $PORT $TOK src/server/server.c $PRT "$T/probe" 1 > "$T/probe.txt" 2>&1
grep DOWN "$T/probe.txt" | head -3
ok "every API call, given bodies and queries of every wrong shape, and broken requests before the token: the server answers after each" "grep -qE '^PROBE [0-9]{4,} requests, 1[0-9]{2} calls, 0 down' '$T/probe.txt' && kill -0 $SPID"
if [ $FAILS -ne 0 ]; then stops; echo "  (how its servers stopped; this test is process $$:)"; sort "$T.stops" 2>/dev/null | uniq -c | sed 's/^/    /'; fi
rm -f "$T.stops"
kill -TERM $SPID; wait $SPID 2>/dev/null
echo; [ $FAILS -eq 0 ] && echo "Server: all checks passed." || { echo "Server: $FAILS checks failed."; exit 1; }
