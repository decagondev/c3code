# Local models and the privacy policy (features/local_models_ui.c, work/local_models, core/agent_process.c, roadmap 20a):
# a local-only project refuses a cloud model; "Local models: use one" lists what Ollama offers; Claude then runs on it
# (its Anthropic-compatible endpoint, nothing else sent home); a policy that names its model puts a thread on it by itself;
# Codex on a local model gets a provider of its own.
L="$W/lmt"; rm -rf "$L" "$W/lmu"; mkdir -p "$L/.c3code" "$W/lmu/.c3code" "$L/.git" "$W/lmu/.git"
printf '{"models":"local-only"}\n' > "$L/.c3code/privacy.json"
printf '{"models":"local-only","use":"ollama/gpt-oss:20b"}\n' > "$W/lmu/.c3code/privacy.json"
python3 - > /tmp/c3regress_ollama.log 2>&1 <<'PY' &
import http.server, json
class H(http.server.BaseHTTPRequestHandler):
    def do_GET(self):
        b = json.dumps({"models": [{"name": "qwen3-coder:30b"}, {"name": "gpt-oss:20b"}]}).encode() if self.path == "/api/tags" else b"{}"
        self.send_response(200); self.send_header("Content-Type", "application/json"); self.send_header("Content-Length", str(len(b))); self.end_headers(); self.wfile.write(b)
    def log_message(self, *a): pass
http.server.HTTPServer(("127.0.0.1", 11434), H).serve_forever()
PY
OPID=$!
sleep 1
fresh <<J
{"current":"l1","tabs":["l1","l2","l3"],"threads":[
 {"uid":"l1","title":"Private","folder":"C:\\\\lmt","mode":0,"provider":0,"session":"","model":"","created":$(now),"updated":$(now)},
 {"uid":"l2","title":"Named","folder":"C:\\\\lmu","mode":0,"provider":0,"session":"","model":"","created":$(now),"updated":$(now)},
 {"uid":"l3","title":"Codex local","folder":"C:\\\\proj","mode":0,"provider":1,"session":"","model":"","created":$(now),"updated":$(now)}]}
J
rm -f "$W/proj/fake_env.txt" "$W/proj/fake_codex_args.txt" "$W/proj/fake_codex_log.txt"
launch
sleep 3; typ "hello"; key Return; sleep 3
palette "local models: use one"; sleep 2.5
shot t82_pick
key Return; sleep 1
typ "hello again"; key Return; sleep 8
key ctrl+Tab; sleep 1; typ "hi"; key Return; sleep 8
key ctrl+Tab; sleep 1
palette "local models: use one"; sleep 2.5
key ctrl+a; typ "ollama/gpt-oss:20b"; key Return; sleep 1
typ "hi codex"; key Return; sleep 8
shot t82_local_models
finish
kill $OPID 2>/dev/null
check "a local-only project: a cloud model refused, with what to do" 'any("keeps it on local models, so claude wasn\x27t started with a cloud model" in e.get("text","") for e in log("l1"))'
check "the pick: what Ollama offers, in the thread; on this thread" 'any("- ollama (Ollama): qwen3-coder:30b, gpt-oss:20b" in e.get("text","") for e in log("l1")) and any("This thread now uses qwen3-coder:30b on ollama (http://localhost:11434): nothing leaves your network" in e.get("text","") for e in log("l1")) and [t["local_ep"] for t in j["threads"] if t["uid"]=="l1"] == ["ollama"]'
check "Claude on it: its Anthropic-compatible endpoint, the model, nothing else sent home" 'all(x in read("'"$L"'/fake_env.txt") for x in ["ANTHROPIC_BASE_URL=http://localhost:11434", "ANTHROPIC_AUTH_TOKEN=ollama", "ANTHROPIC_MODEL=qwen3-coder:30b", "CLAUDE_CODE_DISABLE_NONESSENTIAL_TRAFFIC=1"]) and "--model qwen3-coder:30b" in read("'"$L"'/fake_claude_args.txt") and any("On a local model: qwen3-coder:30b on ollama" in e.get("text","") for e in log("l1"))'
check "a policy that names its model: the thread goes on it by itself" 'any("keeps it on local models: gpt-oss:20b on ollama" in e.get("text","") for e in log("l2")) and "ANTHROPIC_MODEL=gpt-oss:20b" in read("'"$W"'/lmu/fake_env.txt")'
check "Codex on a local model: a provider of its own, in its thread (not -c: roadmap 161)" 'any("thread/start" in l and "\"model_provider\":\"c3local\"" in l and "\"base_url\":\"http://localhost:11434/v1\"" in l and "\"model\":\"gpt-oss:20b\"" in l for l in read("'"$W"'/proj/fake_codex_log.txt").splitlines()) and "c3local" not in read("'"$W"'/proj/fake_codex_args.txt") and "C3_LOCAL_API_KEY=ollama" in read("'"$W"'/proj/fake_env.txt")'
