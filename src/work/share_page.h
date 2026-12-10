/* c3code work: a thread as one self-contained web page to share (roadmap 137, from features/share_html): the
 * conversation's Markdown rendered by text/md_html (code coloured, raw HTML shown but never run, unsafe links dropped),
 * with its own light/dark CSS and no scripts. Only the project folder's name appears, not its path. Portable C. */
#ifndef C3_SHARE_PAGE_H
#define C3_SHARE_PAGE_H
#include <stddef.h>

/* The page (a new string; free it), or NULL. agent: "Claude Code", "Codex"...; model: "" for its default; folder: the
 * project's (its last part only is shown); date: as "2026-12-06" (NULL: today). */
char *share_page_html(const char *title, const char *agent, const char *model, const char *folder, const char *markdown, const char *date);

/* The file's name from a thread's title, as the desktop's dialog offers it: \ / : * ? " < > | as _, 80 characters at
 * most (a whole UTF-8 character), "thread" when empty, then ".html". */
void share_page_file(const char *title, char *out, size_t cap);

#endif
