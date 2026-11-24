# Plugins: a plugin's commands join Ctrl+K; the first run asks for trust (once per manifest); output goes to the
# thread, or to the agent; a broken plugin is skipped, not fatal.
fresh <<J
{"current":"t1","tabs":["t1"],"threads":[{"uid":"t1","title":"T","folder":"C:\\\\proj","mode":0,"provider":0,"session":"","model":"","has_messages":true,"created":$(now),"updated":$(now)}]}
J
mkdir -p "$APP/plugins/hello" "$APP/plugins/broken"
cat > "$APP/plugins/hello/plugin.json" <<'P'
{"name": "Hello", "version": "1.0", "commands": [
  {"title": "Plugin: say where", "run": "where.cmd", "output": "info", "when": "thread"},
  {"title": "Plugin: ask for a review", "run": "review.cmd", "output": "send"}]}
P
printf '@echo folder=%%C3_THREAD_FOLDER%% title=%%C3_THREAD_TITLE%% agent=%%C3_AGENT%%\r\n' > "$APP/plugins/hello/where.cmd"
printf '@echo Please review the work in %%C3_THREAD_TITLE%%\r\n' > "$APP/plugins/hello/review.cmd"
printf '{ not json' > "$APP/plugins/broken/plugin.json"
launch
palette "plugin say where"; sleep 2
key y; sleep 5
palette "plugin ask for a review"; sleep 8
finish
check "the plugin ran with the thread's details, its output in the thread" 'any("folder=C:\\proj" in e.get("text","") and "title=T" in e.get("text","") and "agent=Claude" in e.get("text","") for e in log("t1"))'
check "the second command (same plugin) ran without asking, its output to the agent" 'any(e.get("c3")=="user" and "Please review the work in T" in e.get("text","") for e in log("t1"))'
check "the trust was kept, for this manifest" 'len(j["settings"].get("plugin_trust","")) == 64'
