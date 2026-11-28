# Which hooks run (roadmap 62a): "Which hooks run here?" in the command palette asks the agent (Claude Code's
# get_hooks_listing, Codex's hooks/list for the thread) and says its list in the thread: each hook's event, matcher, what
# it runs and where it's set; those off, or not trusted yet; a hooks file it couldn't read.
fresh <<J
{"current":"a1","tabs":["a1","c1"],"threads":[
 {"uid":"a1","title":"Alpha task","folder":"C:\\\\proj","mode":0,"provider":0,"session":"","model":"","created":$(now),"updated":$(now)},
 {"uid":"c1","title":"Codex task","folder":"C:\\\\proj","mode":1,"provider":1,"session":"","model":"","created":$(now),"updated":$(now)}]}
J
rm -f "$W/proj/input_h.txt" "$W/proj/fake_codex_log.txt"
launch FAKE_STEPS=1 FAKE_INPUT_LOG='C:\proj\input_h.txt'
sleep 3
composer "hello"; sleep 5
palette "Which hooks run here"; sleep 3
key ctrl+Tab; sleep 2
composer "edit the file"; sleep 5
palette "Which hooks run here"; sleep 3
shot t120_hooks_list
finish
H='exec("def H(u): return [e[\"text\"] for e in log(u) if e.get(\"c3\") == \"hooks\"]", globals())'
check "Claude Code asked: get_hooks_listing" '"\"subtype\":\"get_hooks_listing\"" in read(W + "/proj/input_h.txt")'
check "its list: each hook, what it runs, where it's set, those off" "$H"' or (H("a1") and H("a1")[0].startswith("**Claude Code runs 1 hook here** (and some that are off).") and "- `Bash`: `./scripts/check.sh` \u00b7 Project settings \u00b7 times out after 30 s" in H("a1")[0] and "- `notify-send done` \u00b7 User settings \u00b7 **off**" in H("a1")[0])'
check "Codex's, for the thread: one not trusted yet, and a hooks file it couldn't read" "$H"' or (H("c1") and H("c1")[0].startswith("**Codex runs 2 hooks here**") and "**not trusted yet: it doesn\x27t run until you trust it**" in H("c1")[0] and "expected a list of hooks" in H("c1")[0] and "hooks/list" in read(W + "/proj/fake_codex_log.txt"))'
