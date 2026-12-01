# Codex reviews the changes (roadmap 75a): "Have Codex review the changes..." on a Codex thread asks what to review
# (what's not committed; this branch against the default one; the last commit) and sends it as review/start on the
# thread; while it runs, the status line says Codex is reviewing; its review comes as its reply, under a heading. If
# Codex can't, it says why.
fresh <<J
{"current":"c1","tabs":["c1"],"threads":[
 {"uid":"c1","title":"Codex task","folder":"C:\\\\proj","mode":1,"provider":1,"session":"","model":"","created":$(now),"updated":$(now)}]}
J
rm -f "$W/proj/fake_codex_review.txt" "$W"/proj/menu*.txt "$W"/proj/acc_v*.json
probe() { (cd "$W/proj" && wine 'C:\c3\acc_probe.exe' "$@" </dev/null >/dev/null 2>&1); }
launch C3_TEST_MENU_DUMP='C:\proj\menu.txt'
sleep 3
composer "edit the file"; sleep 5
palette "have codex review"
for i in $(seq 1 50); do [ -s "$W/proj/menu.txt" ] && break; sleep 0.2; done; sleep 0.5   # (it asks git first: the menu can take a moment)
cp "$W/proj/menu.txt" "$W/proj/menu1.txt"
key Down; sleep 0.5; key Return; sleep 0.5      # what's not committed
for i in $(seq 1 6); do probe "C:\\proj\\acc_v$i.json"; sleep 0.4; done
sleep 4
shot t133_codex_review
finish
launch FAKE_REVIEW_FAIL=1
sleep 3
composer "edit the file again"; sleep 5
palette "have codex review"; sleep 2
key Down; sleep 0.5; key Return; sleep 3
finish
E='exec("def T(k): return [e.get(\"text\",\"\") for e in log(\"c1\") if e.get(\"c3\") == k]\nimport glob\ndef R(): return [json.loads(open(f).read())[\"status\"][\"name\"] for f in sorted(glob.glob(W + \"/proj/acc_v[0-9]*.json\")) if os.path.getsize(f) > 0]", globals())'
check "asked what to review" '[l.split("\t")[0] for l in read(W + "/proj/menu1.txt").splitlines()][:2] == ["What\x27s not committed", "This branch against main"]'
check "sent as review/start on the thread, inline" '"\"target\":{\"type\":\"uncommittedChanges\"}" in read(W + "/proj/fake_codex_review.txt") and "\"delivery\":\"inline\"" in read(W + "/proj/fake_codex_review.txt")'
check "while it runs, said" "$E"' or any("Codex is reviewing what\x27s not committed" in s or "Running Shell git diff" in s for s in R())'
check "its review, as its reply, under a heading" "$E"' or any(x.startswith("### Codex\x27s review of what\x27s not committed") and "the port is read before the config loads" in x for x in T("text"))'
check "refused: why" "$E"' or any("There are no changes to review" in x for x in T("error"))'
