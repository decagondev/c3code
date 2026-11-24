#include "app/c3.h"

/* this file's own functions */
static BOOL cmd_sharpen_when(Thread *t);
static void cmd_sharpen_run(Thread *t);
static BOOL cmd_unsharpen_when(Thread *t);
static void cmd_unsharpen_run(Thread *t);

/* c3code: features/sharpener.c. Part of the single translation unit built from src/main.c (see ARCHITECTURE.md). */

/* ---------- the prompt sharpener: a rough request becomes a clear brief ---------- */

static int g_sharpen_plain;   /* the helper at work tightens to the plain-language rules (this level), not to a brief */
static void sharpen_go(Thread *t, int plain);
void sharpen_prompt(Thread *t) { sharpen_go(t, 0); }
void sharpen_tighten(Thread *t) { int l = t ? thread_plain_level(t) : PL_OFF; sharpen_go(t, l > PL_OFF ? l : PL_STANDARD); }

static void sharpen_go(Thread *t, int plain)
{
    if (!t) return;
    int n = GetWindowTextLengthW(g_input);
    if (n < 8) { wcscpy(g_flash, plain ? L"Type a request first, then Tighten this to plain language rewrites it" : L"Type a request first, then Ctrl+Shift+S turns it into a clear brief"); g_flash_tick = GetTickCount(); InvalidateRect(g_hwnd, &g_rc_status, FALSE); return; }
    for (int i = 0; i < g_nthreads; i++) if (g_threads[i]->scratch_for == t->id) return;   /* already on it */
    char *text = edit_text_utf8(g_input);
    { char *d = text; for (char *q = text; *q; q++) if (*q != '\r') *d++ = *q; *d = 0; }
    Thread *sc = thread_new(t->wt_main[0] ? WT(t->wt_main) : WT(t->folder), t->provider == PROV_CLAUDE || t->provider == PROV_CODEX ? 2 : 0, t->provider);
    if (!sc) { free(text); return; }
    sc->scratch_for = t->id;
    sc->scratch_done = sharpen_done;
    strcpy(sc->model_sel, t->model_sel);
    if (IS_ACP(sc->provider)) {   /* a read-only mode, where the agent has one */
        const AcpCatalog *c = &g_acp[sc->provider];
        for (int i = 0; i < c->nmodes; i++) if (!strcmp(c->modes[i].id, "plan") || !strcmp(c->modes[i].id, "ask")) { snprintf(sc->acp_mode, sizeof sc->acp_mode, "%s", c->modes[i].id); break; }
    }
    const char *q = route_model(sc->provider, ROLE_QUICK);
    if (q) snprintf(sc->model_sel, sizeof sc->model_sel, "%s", q);
    free(t->sharpen_orig);
    t->sharpen_orig = xstrdup(text);
    g_sharpen_plain = plain;
    size_t cap = strlen(text) + 1200;
    char *pr = plain ? plain_tighten_prompt(plain, text) : malloc(cap);
    if (!plain) snprintf(pr, cap, "Rewrite this request as a clear brief for a coding agent working in this repository. Keep the person's intent exactly; don't "
             "invent requirements. You may look at the code to name the right files. Use this shape:\n\n"
             "<one line: the goal>\n\nAcceptance criteria:\n- <verifiable outcome>\n\nLikely files: @path ... (only files you checked exist)\n\n"
             "Open questions: (at most three, only if the request is genuinely ambiguous; leave the section out otherwise)\n\n"
             "Reply with the brief only, nothing before or after it.\n\nThe request:\n%s", text);
    free(text);
    send_text(sc, pr, NULL, NULL);
    free(pr);
    wcscpy(g_flash, plain ? L"Tightening it to plain language\x2026" : L"Sharpening the prompt\x2026");
    g_flash_tick = GetTickCount();
    InvalidateRect(g_hwnd, &g_rc_status, FALSE);
}

void sharpen_done(Thread *sc)   /* the brief goes into the message box it came from; the helper goes away */
{
    Thread *t = thread_by_id(sc->scratch_for);
    int n = 0;
    char *storage = NULL, **v = log_lines(sc, &n, &storage);
    int from = n - 1;
    while (from > 0 && !line_is_user(v[from])) from--;
    char *brief = n ? reply_text(v, from, n) : NULL;
    free(v);
    free(storage);
    if (t && brief && *brief && sc->offer != 1) {
        size_t L = strlen(brief);
        while (L && (brief[L - 1] == '\n' || brief[L - 1] == ' ')) brief[--L] = 0;
        if (t == g_cur) composer_set(brief); else { free(t->draft); t->draft = utf8_to_wide(brief); }   /* drafts are wide */
        wcscpy(g_flash, g_sharpen_plain ? L"Tightened to plain language: review it, then send (Ctrl+K > Restore my original prompt to undo)" : L"Sharpened: review it, then send (Ctrl+K > Restore my original prompt to undo)");
    } else wcscpy(g_flash, g_sharpen_plain ? L"Couldn't tighten it; your text is unchanged" : L"Couldn't sharpen the prompt; your text is unchanged");
    g_flash_tick = GetTickCount();
    InvalidateRect(g_hwnd, &g_rc_status, FALSE);
    free(brief);
    sc->scratch_for = -1;   /* still hidden while it's deleted */
    PostMessageW(g_hwnd, WM_APP + 22, (WPARAM)sc->id, 0);
}

/* ---- its commands in the palette (ui/commands.h) ---- */

static BOOL cmd_sharpen_when(Thread *t) { return !!(t); }
static void cmd_sharpen_run(Thread *t) { (void)t; if (t) sharpen_prompt(t); }
CMD(k_cmd_sharpen, 50, L"Sharpen this prompt", L"a clear brief with acceptance criteria", L"Ctrl+Shift+S", NULL, NULL, cmd_sharpen_when, cmd_sharpen_run)

static BOOL cmd_unsharpen_when(Thread *t) { return !!(t && t->sharpen_orig); }
static void cmd_unsharpen_run(Thread *t) { (void)t; if (t && t->sharpen_orig) { composer_set(t->sharpen_orig); SetFocus(g_input); } }
CMD(k_cmd_unsharpen, 51, L"Restore my original prompt", NULL, NULL, NULL, NULL, cmd_unsharpen_when, cmd_unsharpen_run)
