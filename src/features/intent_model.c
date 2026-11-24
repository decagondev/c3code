/* c3code: features/intent_model.c. When the rules (work/intent) don't know a request, and you ask: a quick model picks
 * which command you meant, from the commands that apply now, by their exact names. Its pick opens in the palette, marked
 * as its suggestion, for you to run or not; an answer that isn't one of the names is no answer. */
#include "app/c3.h"
#include "work/intent.h"

static char *g_names[160];
static int g_nnames;

static void intent_model_done(Thread *sc)
{
    int n = 0;
    char *storage = NULL, **v = log_lines(sc, &n, &storage);
    int from = n - 1;
    while (from > 0 && !line_is_user(v[from])) from--;
    char *reply = n ? reply_text(v, from, n) : NULL;
    free(v);
    free(storage);
    int pick = sc->offer != 1 ? intent_pick(reply, (const char *const *)g_names, g_nnames) : -1;
    if (pick >= 0) {
        pal_open_with(g_names[pick]);   /* its suggestion, at the top: Enter runs it */
        wcscpy(g_flash, L"The quick model's suggestion is at the top: Enter runs it, Esc doesn't");
    } else wcscpy(g_flash, L"The quick model didn't find a command for that (nothing was done)");
    g_flash_tick = GetTickCount();
    InvalidateRect(g_hwnd, &g_rc_status, FALSE);
    free(reply);
    for (int i = 0; i < g_nnames; i++) free(g_names[i]);
    g_nnames = 0;
    sc->scratch_for = -1;
    PostMessageW(g_hwnd, WM_APP + 22, (WPARAM)sc->id, 0);   /* the helper goes away */
}

void intent_ask_model(Thread *t, const char *phrase)
{
    if (!t || !phrase || !*phrase) return;
    for (int i = 0; i < g_nthreads; i++) if (g_threads[i]->scratch_done == intent_model_done && g_threads[i]->scratch_for >= 0) return;   /* already asking */
    for (int i = 0; i < g_nnames; i++) free(g_names[i]);
    g_nnames = 0;
    size_t cap = 2000, len = 0;
    char *list = malloc(cap);
    list[0] = 0;
    for (int i = 0; i < cmd_count() && g_nnames < 160; i++) {   /* the commands that apply now, by name */
        const Command *c = cmd_at(i);
        if (!c || !c->label || (c->when && !c->when(t)) || (c->when_ctx && !c->when_ctx(t, c->ctx))) continue;
        char *l8 = wide_to_utf8(c->label_fn ? c->label_fn(t) : c->label);
        if (!l8 || !*l8) { free(l8); continue; }
        size_t L = strlen(l8);
        if (len + L + 4 > cap) { cap = (len + L + 4) * 2; list = realloc(list, cap); }
        len += (size_t)snprintf(list + len, cap - len, "- %s\n", l8);
        g_names[g_nnames++] = l8;
    }
    Thread *sc = thread_new(WT(t->folder), t->provider == PROV_CLAUDE || t->provider == PROV_CODEX ? 2 : 0, t->provider);   /* read-only */
    if (!sc) { free(list); return; }
    sc->scratch_for = t->id;
    sc->scratch_done = intent_model_done;
    const char *q = route_model(sc->provider, ROLE_QUICK);
    if (q) snprintf(sc->model_sel, sizeof sc->model_sel, "%s", q);
    size_t pc = len + strlen(phrase) + 600;
    char *pr = malloc(pc);
    snprintf(pr, pc, "Someone typed this into a coding app's command palette:\n\n%s\n\nWhich ONE of these commands did they mean? Reply with its name "
             "exactly as written below, and nothing else. If none of them fits, reply NONE. Don't read or change any files.\n\n%s", phrase, list);
    free(list);
    send_text(sc, pr, NULL, NULL);
    free(pr);
    wcscpy(g_flash, L"Asking a quick model which command you meant\x2026");
    g_flash_tick = GetTickCount();
    InvalidateRect(g_hwnd, &g_rc_status, FALSE);
}
