# Codex in a thread's other repositories (roadmap 100): a Codex thread in Auto mode that also works in C:\proj2. Codex
# is given it as a writable root of its folder sandbox as the thread starts (thread/start's config), is asked for its
# skills there too, and a skill of it goes with "$"; a mode switched in place to read-only and back to Auto keeps it
# writable; the first message still names it.
mkdir -p "$W/proj2"
fresh <<J
{"current":"c1","tabs":["c1"],"threads":[{"uid":"c1","title":"C","folder":"C:\\\\proj","extra_dirs":"C:\\\\proj2","mode":1,"provider":1,"session":"","model":"","has_messages":false,"created":$(now),"updated":$(now)}]}
J
rm -f "$W/proj/fake_codex_log.txt"
launch FAKE_CODEX_SKILLS=1
sleep 3
composer "edit the file"; sleep 6
palette "read only mode"; sleep 2
composer "look around"; sleep 5
palette "auto mode"; sleep 2
composer "\$api-deploy ship it"; sleep 5
shot t157_codex_roots
finish
I='exec("def L(): return [l for l in read(W + \"/proj/fake_codex_log.txt\").splitlines() if l.strip()]\ndef M(m): return [l for l in L() if (\"\\\"method\\\":\\\"\" + m + \"\\\"\") in l]", globals())'
check "writable as the thread started: thread/start's config" "$I"' or any("\"sandbox_workspace_write\":{\"writable_roots\":[\"C:\\\\proj2\"]}" in l and "\"sandbox\":\"workspace-write\"" in l for l in M("thread/start"))'
check "its skills asked for there too" "$I"' or any("\"cwds\":[\"C:\\\\proj\",\"C:\\\\proj2\"]" in l for l in M("skills/list"))'
check "read-only switched in place: read-only" "$I"' or any("look around" in l and "\"sandboxPolicy\":{\"type\":\"readOnly\"}" in l for l in M("turn/start"))'
check "Auto again: still writable there" "$I"' or any("ship it" in l and "\"sandboxPolicy\":{\"type\":\"workspaceWrite\",\"writableRoots\":[\"C:\\\\proj2\"]}" in l for l in M("turn/start"))'
check "its skill went with \$" "$I"' or any("\"type\":\"skill\",\"name\":\"api-deploy\"" in l and "proj2" in l for l in M("turn/start"))'
check "the first message still names it" "$I"' or any("edit the file" in l and "C:\\\\proj2" in l for l in M("turn/start"))'
