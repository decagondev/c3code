/* c3code: features/codex_review.c. Codex reviews the changes (roadmap 75a): "Have Codex review the changes..." in the
 * command palette, on a Codex thread, asks what to review (what's not committed; this branch against the default one;
 * the last commit) and sends it as review/start on the thread (engine/turn). It's a turn: what's running now says
 * "Codex is reviewing ...", and its review comes as its reply, under a heading. */
#include "app/c3.h"
#include "ui/commands.h"

static void strip_nl(char *s) { if (!s) return; size_t L = strlen(s); while (L && (s[L - 1] == '\n' || s[L - 1] == '\r' || s[L - 1] == ' ')) s[--L] = 0; }

static BOOL when_codex_review(Thread *t) { return t && t->provider == PROV_CODEX; }   /* (in a folder that isn't a repository, Codex says why it can't) */
static void run_review(Thread *t)
{
    if (t->session.busy) { wcscpy(g_flash, L"Wait for the turn to finish first"); g_flash_tick = GetTickCount(); return; }
    char *folder = wide_to_utf8(WT(t->folder));
    int code = 1;
    char base[200] = "main", sha[64] = "", subject[200] = "";
    char *o = folder ? git_run(folder, NULL, &code, "rev-parse --abbrev-ref origin/HEAD") : NULL;   /* the default branch: origin's */
    if (o && code == 0) { strip_nl(o); const char *sl = strchr(o, '/'); if (sl && sl[1]) snprintf(base, sizeof base, "%.190s", sl + 1); }
    free(o);
    o = folder ? git_run(folder, NULL, &code, "log -1 --format=%%H%%x09%%s") : NULL;   /* the last commit, and its subject */
    if (o && code == 0) {
        strip_nl(o);
        char *tab = strchr(o, '\t');
        if (tab && tab - o == 40) { *tab = 0; snprintf(sha, sizeof sha, "%s", o); snprintf(subject, sizeof subject, "%.190s", tab + 1); }
    }
    free(o);
    free(folder);
    HMENU m = CreatePopupMenu();
    wchar_t line[400], *bw = utf8_to_wide(base), *sw = utf8_to_wide(subject);
    AppendMenuW(m, MF_STRING, 1, L"What's not committed");
    _snwprintf(line, 399, L"This branch against %ls", bw ? bw : L"main"); line[399] = 0;
    AppendMenuW(m, MF_STRING, 2, line);
    if (sha[0]) { _snwprintf(line, 399, L"The last commit: %.60ls", sw ? sw : L""); line[399] = 0; AppendMenuW(m, MF_STRING, 3, line); }
    free(bw); free(sw);
    menu_test_dump(m);
    RECT r;
    GetWindowRect(g_input, &r);
    int cmd = TrackPopupMenu(m, TPM_RETURNCMD | TPM_LEFTALIGN | TPM_BOTTOMALIGN | TPM_NONOTIFY, r.left, r.top - S(4), 0, g_hwnd, NULL);
    DestroyMenu(m);
    if (cmd < 1 || cmd > 3) return;
    char what[300];
    if (cmd == 1) snprintf(what, sizeof what, "what's not committed");
    else if (cmd == 2) snprintf(what, sizeof what, "this branch against %s", base);
    else snprintf(what, sizeof what, "the last commit (%.7s: %.200s)", sha, subject);
    if (!t->session.agent.running || !turn_review(&t->tn, cmd == 1 ? "uncommittedChanges" : cmd == 2 ? "baseBranch" : "commit", cmd == 2 ? base : cmd == 3 ? sha : NULL, cmd == 3 ? subject : NULL, what)) {
        log_c3(t, "info", "Codex's session isn't running: send a message first, then ask for a review.");
        return;
    }
    t->session.busy = TRUE;
    t->session.turn_start = GetTickCount();
    char m8[400];
    snprintf(m8, sizeof m8, "Asked Codex to review %s.", what);
    log_c3(t, "info", m8);
    update_controls();
    invalidate_chrome();
    ev_publish(EV_CHANGED, t->id, NULL, NULL);
}
CMD(k_cmd_codex_review, 107, L"Have Codex review the changes\x2026", L"Codex's own review: what's not committed, this branch, or the last commit", NULL, NULL, NULL, when_codex_review, run_review)
