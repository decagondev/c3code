/* c3code: features/plain_check.c. The plain-language checker on the desktop (roadmap 26a): work/ste_check marks what in
 * the agent's reply breaks the rules of the level its thread is at (work/plain_lang). After each turn in the mode, a
 * score in the status bar; "Check the last reply" puts the marks in the thread; with "hand back the worst sentences" on
 * (standard or strict), up to three of them go back to the agent to rewrite, at most twice a request, as the
 * definition of done hands back failures. A copy of the ASD-STE100 dictionary you provide marks words outside it. */
#include "app/c3.h"
#include "work/turn_steps.h"

static BOOL g_ste_handback;            /* hand the worst sentences back (off unless you turn it on) */
static char g_ste_dict_path[MAX_PATH * 3];
static SteDict g_ste_dict;
#define STE_HANDBACKS 2

static void ste_flash(const char *m) { wchar_t *w = utf8_to_wide(m); _snwprintf(g_flash, 119, L"%ls", w ? w : L""); g_flash[119] = 0; free(w); g_flash_tick = GetTickCount(); InvalidateRect(g_hwnd, &g_rc_status, FALSE); }

static void push_text(char **o, size_t *n, size_t *cap, const char *s)
{
    size_t L = strlen(s);
    if (*n + L + 3 > *cap) { while (*n + L + 3 > *cap) *cap = *cap ? *cap * 2 : 1024; *o = realloc(*o, *cap); }
    if (*n) { memcpy(*o + *n, "\n\n", 2); *n += 2; }
    memcpy(*o + *n, s, L);
    *n += L;
    (*o)[*n] = 0;
}

char *thread_last_reply(Thread *t)   /* what the agent said in its last turn: its text, not its tools' (a new string, or NULL) */
{
    int n = 0, from, to;
    char *storage = NULL, **v = log_lines(t, &n, &storage), *o = NULL;
    size_t on = 0, cap = 0;
    if (turn_bounds(v, n, -1, &from, &to)) for (int i = from; i < to; i++) {
        cJSON *e = cJSON_Parse(v[i]);
        const char *c3 = e ? jstr(e, "c3") : NULL, *type = e ? jstr(e, "type") : NULL;
        if (c3 && !strcmp(c3, "text") && jstr(e, "text")) push_text(&o, &on, &cap, jstr(e, "text"));
        else if (type && !strcmp(type, "assistant") && !jstr(e, "parent_tool_use_id")) {
            const cJSON *b;
            cJSON_ArrayForEach(b, cJSON_GetObjectItemCaseSensitive(cJSON_GetObjectItemCaseSensitive(e, "message"), "content")) {
                const char *bt = jstr(b, "type");
                if (bt && !strcmp(bt, "text") && jstr(b, "text")) push_text(&o, &on, &cap, jstr(b, "text"));
            }
        }
        cJSON_Delete(e);
    }
    free(v);
    free(storage);
    return o;
}

static void ste_check_last(Thread *t, BOOL quiet)
{
    char *text = thread_last_reply(t);
    if (!text) { if (!quiet) ste_flash("There's no reply to check yet."); return; }
    int l = thread_plain_level(t);
    SteReport r;
    ste_check(text, l, g_ste_dict.n ? &g_ste_dict : NULL, &r);
    char *md = ste_report_md(text, &r, 12);
    emit_c3(t, c3_event("plain_check", md));
    thread_render_all(t);
    free(md);
    ste_report_free(&r);
    free(text);
}

static BOOL ste_after_turn(Thread *t)   /* after a turn in the mode: its score; the worst sentences back, if that's on */
{
    if (!t || t->scratch_for || t->loop_id) return FALSE;
    if (!t->ste_handback_sent) t->ste_handbacks = 0;   /* (this turn answered you: a new request) */
    t->ste_handback_sent = FALSE;
    int l = thread_plain_level(t);
    if (l <= PL_OFF) return FALSE;
    char *text = thread_last_reply(t);
    if (!text) return FALSE;
    SteReport r;
    ste_check(text, l, g_ste_dict.n ? &g_ste_dict : NULL, &r);
    int marked = 0;
    for (int i = 0; i < r.ns; i++) marked += r.s[i].nmarks > 0;
    char m[300];
    if (r.ns) {
        snprintf(m, sizeof m, "Plain language (%s): %d of %d sentence%s keep%s to the rules%s", plain_level_name(l), r.ns - marked, r.ns, r.ns == 1 ? "" : "s", r.ns - marked == 1 ? "s" : "",
                 marked ? " (Ctrl+K > Plain language: check the last reply)" : ".");
        ste_flash(m);
    }
    BOOL took = FALSE;
    char *back = g_ste_handback && l >= PL_STANDARD && t->ste_handbacks < STE_HANDBACKS ? ste_handback(text, &r, 3) : NULL;
    if (back) {
        t->ste_handbacks++;
        t->ste_handback_sent = TRUE;
        snprintf(m, sizeof m, "The checker handed %s back to the agent to rewrite (%d/100).", "the worst sentences", r.score);
        log_c3(t, "info", m);
        send_text(t, back, NULL, NULL);
        took = TRUE;
    }
    free(back);
    ste_report_free(&r);
    free(text);
    return took;
}
AFTER_TURN(k_at_ste, 5, ste_after_turn)   /* (before the others: a hand-back is the turn's next step) */

/* ---- its commands ---- */

static BOOL cmd_ste_when(Thread *t) { return t && t->has_messages; }
static void cmd_ste_check_run(Thread *t) { ste_check_last(t, FALSE); }
CMD(k_cmd_ste_check, 97, L"Plain language: check the last reply", L"what breaks the rules (long sentences, the passive, noun clusters, vague words...), marked; no model", NULL, NULL, NULL, cmd_ste_when, cmd_ste_check_run)

static const wchar_t *cmd_ste_hb_label(Thread *t) { (void)t; return g_ste_handback ? L"Plain language: stop handing back the worst sentences" : L"Plain language: hand back the worst sentences"; }
static void cmd_ste_hb_run(Thread *t)
{
    (void)t;
    g_ste_handback = !g_ste_handback;
    save_index();
    ste_flash(g_ste_handback ? "In standard or strict, the worst sentences go back to the agent to rewrite, at most twice a request." : "The worst sentences aren't handed back now.");
}
CMD(k_cmd_ste_hb, 98, NULL, L"in standard or strict: up to three, at most twice a request", NULL, cmd_ste_hb_label, NULL, NULL, cmd_ste_hb_run)

static void cmd_ste_dict_run(Thread *t)
{
    (void)t;
    if (g_ste_dict.n) {   /* a dictionary in use: stop using it */
        ste_dict_free(&g_ste_dict);
        g_ste_dict_path[0] = 0;
        save_index();
        ste_flash("The checker doesn't use a dictionary now.");
        return;
    }
    wchar_t file[MAX_PATH] = L"";
    OPENFILENAMEW of = { 0 };
    of.lStructSize = sizeof of;
    of.hwndOwner = g_hwnd;
    of.lpstrFilter = L"Word lists (*.txt;*.csv)\0*.txt;*.csv\0All files (*.*)\0*.*\0";
    of.lpstrFile = file;
    of.nMaxFile = MAX_PATH;
    of.lpstrTitle = L"Your copy of the ASD-STE100 dictionary (a word a line)";
    of.Flags = OFN_FILEMUSTEXIST | OFN_NOCHANGEDIR;
    if (!GetOpenFileNameW(&of)) return;
    char *p8 = wide_to_utf8(file), err[300], m[400];
    int n = p8 ? ste_dict_load(&g_ste_dict, p8, err, sizeof err) : 0;
    if (n) { snprintf(g_ste_dict_path, sizeof g_ste_dict_path, "%s", p8); save_index(); snprintf(m, sizeof m, "The checker marks words outside your dictionary (%d words).", n); }
    else snprintf(m, sizeof m, "%s", err);
    ste_flash(m);
    free(p8);
}
static const wchar_t *cmd_ste_dict_label(Thread *t) { (void)t; return g_ste_dict.n ? L"Plain language: stop using the dictionary" : L"Plain language: use your STE dictionary\x2026"; }
CMD(k_cmd_ste_dict, 99, NULL, L"a copy of the ASD-STE100 dictionary you have (c3code doesn't ship it): a word a line", NULL, cmd_ste_dict_label, NULL, NULL, cmd_ste_dict_run)

static void ste_save(cJSON *st) { cJSON_AddBoolToObject(st, "plain_handback", g_ste_handback); if (g_ste_dict_path[0]) cJSON_AddStringToObject(st, "plain_dictionary", g_ste_dict_path); }
static void ste_load(const cJSON *st)
{
    g_ste_handback = cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(st, "plain_handback"));
    const char *p = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(st, "plain_dictionary"));
    char err[300];
    ste_dict_free(&g_ste_dict);
    g_ste_dict_path[0] = 0;
    if (p && ste_dict_load(&g_ste_dict, p, err, sizeof err)) snprintf(g_ste_dict_path, sizeof g_ste_dict_path, "%s", p);
}
SETTINGS_HOOK(k_sh_ste, ste_save, ste_load)
