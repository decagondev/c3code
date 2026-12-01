# Codex's web searches and the images it views (roadmap 81): each a step, by its action (a search, a page opened, text
# found in a page), named as Claude's are (WebSearch, WebFetch); an image it viewed, its path a link that opens it.
fresh <<J
{"current":"c1","tabs":["c1"],"threads":[{"uid":"c1","title":"C","folder":"C:\\\\proj","mode":1,"provider":1,"session":"","model":"","has_messages":false,"created":$(now),"updated":$(now)}]}
J
printf "\x89PNG\r\n\x1a\n" > "$W/proj/shot.png"   # the image it views, there to open
launch FAKE_STEPS=1
composer "search the web"; sleep 5
shot t139_codex_web_steps
rm -f "$W/proj/shot.png"
finish
tool() { echo "any(e.get('c3') == 'tool' and e.get('name') == '$1' and e.get('detail') == \"$2\" for e in log('c1'))"; }
check "a search: WebSearch, what it searched for" "$(tool WebSearch 'sqlite wal mode')"
check "a page opened, and text found in it: WebFetch, the page" "$(tool WebFetch 'https://sqlite.org/wal.html') and $(tool WebFetch "'checkpoint' in https://sqlite.org/wal.html")"
check "an image it viewed: its path, to open" "any(e.get('c3') == 'tool' and e.get('name') == 'ViewImage' and e.get('detail') == 'C:\\\\proj\\\\shot.png' and e.get('path') for e in log('c1'))"
check "and its reply" "any('WAL mode it is' in json.dumps(e) for e in log('c1'))"
