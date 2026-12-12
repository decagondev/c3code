# A sandbox policy: each agent's own sandbox, configured (Codex: workspace-write, no network); none, said plainly
# (Claude on native Windows); and under a strict policy, an agent that can't be sandboxed doesn't start.
source ./repo.sh
if ! make_repo; then echo "  skip  (no Git for Windows)"; return 0; fi
mkdir -p "$W/rtest/.c3code" "$W/strict/.c3code"
printf '{"files":"project","network":false}\n' > "$W/rtest/.c3code/sandbox.json"
printf '{"files":"project","network":false,"strict":true}\n' > "$W/strict/.c3code/sandbox.json"
rm -f "$W/rtest/fake_codex_args.txt" "$W/rtest/fake_codex_log.txt" "$W/strict/fake_claude_args.txt"
fresh <<J
{"current":"x1","tabs":["x1","c1","s1"],"threads":[
 {"uid":"x1","title":"X","folder":"C:\\\\rtest","mode":0,"provider":1,"session":"","model":"","has_messages":false,"created":$(now),"updated":$(now)},
 {"uid":"c1","title":"C","folder":"C:\\\\rtest","mode":0,"provider":0,"session":"","model":"","has_messages":false,"created":$(now),"updated":$(now)},
 {"uid":"s1","title":"S","folder":"C:\\\\strict","mode":0,"provider":0,"session":"","model":"","has_messages":false,"created":$(now),"updated":$(now)}]}
J
launch
composer "hello codex"; sleep 6; key alt+a; sleep 2; key alt+a; sleep 4
key ctrl+2; sleep 1; composer "hello claude"; sleep 6
key ctrl+3; sleep 1; composer "hello strict"; sleep 4
finish
check "Codex started in its sandbox: workspace-write, no network, in its thread (not -c: roadmap 161)" 'any("thread/start" in l and "\"sandbox\":\"workspace-write\"" in l and "\"sandbox_workspace_write\":{\"network_access\":false}" in l for l in read(W + "/rtest/fake_codex_log.txt").splitlines()) and read(W + "/rtest/fake_codex_args.txt") and "sandbox_mode" not in read(W + "/rtest/fake_codex_args.txt")'
check "and the thread says so, Windows' weaker network blocking included" 'any(e.get("c3")=="info" and "Sandbox (partial)" in e.get("text","") and "weaker" in e["text"] for e in log("x1"))'
check "Claude on native Windows: not sandboxed, said plainly" 'any(e.get("c3")=="info" and e.get("text","").startswith("Not sandboxed: Claude Code") for e in log("c1"))'
check "strict: an agent that can't be sandboxed doesn't start" 'any(e.get("c3")=="error" and "won\u0027t start" in e.get("text","") for e in log("s1")) and not os.path.exists(W + "/strict/fake_claude_args.txt")'
