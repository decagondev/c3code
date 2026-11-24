/* c3code: features/phone_notify.c. Phone notifications: when a thread needs you, finishes or fails, a push through
 * ntfy (a topic address) or a Telegram bot (its token sealed for your Windows account). By default only while c3code
 * isn't the window in front. Listens on the event bus; sends on a background thread (work/push_req builds requests). */
#include "app/c3.h"
#include "work/push_req.h"
#include "work/focus.h"

int g_push_service;            /* 0 off, 1 ntfy, 2 Telegram */
char g_push_ntfy[512];         /* the topic's address */
char *g_push_tg_sealed;        /* the bot token, sealed (pl_protect) */
char g_push_tg_chat[64];
char g_push_tg_api[200];       /* empty: api.telegram.org (tests point it elsewhere) */
BOOL g_push_needs = TRUE, g_push_done = TRUE, g_push_fail = TRUE, g_push_away_only = TRUE;
char g_push_quiet[16];            /* quiet hours ("22:00-08:00"): pushes held, then one digest */
BOOL g_push_quiet_urgent = TRUE;  /* ...except a thread that needs you */
static int g_held_done, g_held_fail, g_held_needs;
static UINT_PTR g_digest_timer;

typedef struct { char *title, *message, *tags; } PushJob;
static void push_worker(void *arg)
{
    PushJob *j = arg;
    PushReq r;
    int ok = 0;
    if (g_push_service == 1) ok = push_ntfy(g_push_ntfy, j->title, j->message, j->tags, &r);
    else if (g_push_service == 2) {
        char *tok = g_push_tg_sealed ? pl_unprotect(g_push_tg_sealed) : NULL;
        ok = push_telegram(g_push_tg_api, tok, g_push_tg_chat, j->title, j->message, &r);
        if (tok) { memset(tok, 0, strlen(tok)); free(tok); }
    }
    if (ok) {
        int st = 0;
        char err[160];
        free(pl_https_request("POST", r.url, r.headers, r.body, &st, err, sizeof err));
        push_req_free(&r);
    }
    free(j->title); free(j->message); free(j->tags);
    free(j);
}

static BOOL c3code_in_front(void)   /* is the window in front one of ours (the main window, an editor, a dialog)? */
{
    HWND fg = GetForegroundWindow();
    DWORD pid = 0;
    if (fg) GetWindowThreadProcessId(fg, &pid);
    return fg && pid == GetCurrentProcessId();
}

static int minute_now(void) { SYSTEMTIME st; GetLocalTime(&st); return st.wHour * 60 + st.wMinute; }
static void push_now(const char *title, const char *message, const char *tags);

static void CALLBACK digest_tick(HWND h, UINT m, UINT_PTR id, DWORD t)   /* quiet hours over: what happened, in one */
{
    (void)h; (void)m; (void)id; (void)t;
    if (quiet_hours_now(g_push_quiet, minute_now())) return;
    if (g_held_done + g_held_fail + g_held_needs) {
        char msg[200];
        int n = snprintf(msg, sizeof msg, "While you were away:");
        if (g_held_done) n += snprintf(msg + n, sizeof msg - (size_t)n, " %d finished%s", g_held_done, g_held_fail || g_held_needs ? "," : "");
        if (g_held_fail) n += snprintf(msg + n, sizeof msg - (size_t)n, " %d failed%s", g_held_fail, g_held_needs ? "," : "");
        if (g_held_needs) snprintf(msg + n, sizeof msg - (size_t)n, " %d need%s you", g_held_needs, g_held_needs == 1 ? "s" : "");
        push_now("c3code: a digest", msg, "sunrise");
    }
    g_held_done = g_held_fail = g_held_needs = 0;
    KillTimer(NULL, g_digest_timer);
    g_digest_timer = 0;
}

static void push_send(const char *title, const char *message, const char *tags, BOOL test)
{
    if (!g_push_service || (!test && g_push_away_only && c3code_in_front())) return;
    int urgent = tags && !strcmp(tags, "raising_hand");
    if (!test && quiet_hours_now(g_push_quiet, minute_now()) && !(urgent && g_push_quiet_urgent)) {   /* quiet hours: held for the digest */
        if (urgent) g_held_needs++; else if (tags && !strcmp(tags, "x")) g_held_fail++; else g_held_done++;
        if (!g_digest_timer) g_digest_timer = SetTimer(NULL, 0, 60000, digest_tick);
        return;
    }
    push_now(title, message, tags);
}

static void push_now(const char *title, const char *message, const char *tags)
{
    PushJob *j = calloc(1, sizeof *j);
    j->title = xstrdup(title);
    j->message = xstrdup(message);
    j->tags = xstrdup(tags ? tags : "");
    pl_thread_start(push_worker, j);
}

static void on_attention(const Event *e, void *ctx)   /* a thread needs you */
{
    (void)ctx;
    Thread *t = thread_by_id(e->thread);
    if (!t || !g_push_needs || t->scratch_for) return;
    char title[300], msg[600];
    snprintf(title, sizeof title, "c3code: %.200s", t->title);
    snprintf(msg, sizeof msg, "%s %s%s%.400s", k_prov_names_a[t->provider], e->text ? e->text : "needs you", e->data ? ": " : "", e->data ? (const char *)e->data : "");
    push_send(title, msg, "raising_hand", FALSE);
}

static void on_turn_done(const Event *e, void *ctx)   /* a turn finished, or failed */
{
    (void)ctx;
    Thread *t = thread_by_id(e->thread);
    if (!t || t->scratch_for) return;
    BOOL failed = t->offer == 1;   /* Retry is on offer: it went wrong */
    if ((failed && !g_push_fail) || (!failed && !g_push_done)) return;
    char title[300], msg[300];
    snprintf(title, sizeof title, "c3code: %.200s", t->title);
    snprintf(msg, sizeof msg, failed ? "%s's turn failed." : "%s finished its turn.", k_prov_names_a[t->provider]);
    push_send(title, msg, failed ? "x" : "white_check_mark", FALSE);
}

__attribute__((constructor)) static void push_listen(void)
{
    ev_subscribe(EV_ATTENTION, on_attention, NULL);
    ev_subscribe(EV_TURN_DONE, on_turn_done, NULL);
}

/* ---- settings: one menu ---- */

static void push_menu(void)
{
    enum { M_NTFY = 1, M_TG, M_OFF, M_NEEDS, M_DONE, M_FAIL, M_AWAY, M_TEST, M_QUIET, M_QUIET_URGENT };
    HMENU m = CreatePopupMenu();
    AppendMenuW(m, MF_STRING | (g_push_service == 1 ? MF_CHECKED : 0), M_NTFY, L"Use ntfy\x2026");
    AppendMenuW(m, MF_STRING | (g_push_service == 2 ? MF_CHECKED : 0), M_TG, L"Use a Telegram bot\x2026");
    AppendMenuW(m, MF_STRING | (!g_push_service ? MF_CHECKED : 0), M_OFF, L"Off");
    AppendMenuW(m, MF_SEPARATOR, 0, NULL);
    UINT on = g_push_service ? 0 : MF_GRAYED;
    AppendMenuW(m, MF_STRING | on | (g_push_needs ? MF_CHECKED : 0), M_NEEDS, L"When a thread needs you");
    AppendMenuW(m, MF_STRING | on | (g_push_done ? MF_CHECKED : 0), M_DONE, L"When a turn finishes");
    AppendMenuW(m, MF_STRING | on | (g_push_fail ? MF_CHECKED : 0), M_FAIL, L"When a turn fails");
    AppendMenuW(m, MF_STRING | on | (g_push_away_only ? MF_CHECKED : 0), M_AWAY, L"Only when c3code isn't in front");
    wchar_t ql[80];
    _snwprintf(ql, 79, g_push_quiet[0] ? L"Quiet hours: %hs\x2026" : L"Quiet hours\x2026", g_push_quiet);
    ql[79] = 0;
    AppendMenuW(m, MF_STRING | on, M_QUIET, ql);
    AppendMenuW(m, MF_STRING | on | (g_push_quiet_urgent ? MF_CHECKED : 0), M_QUIET_URGENT, L"In quiet hours, still tell me when a thread needs me");
    AppendMenuW(m, MF_SEPARATOR, 0, NULL);
    AppendMenuW(m, MF_STRING | on, M_TEST, L"Send a test notification");
    POINT pt;
    GetCursorPos(&pt);
    int cmd = TrackPopupMenu(m, TPM_RETURNCMD | TPM_NONOTIFY, pt.x, pt.y, 0, g_hwnd, NULL);
    DestroyMenu(m);
    switch (cmd) {
    case M_NTFY: {
        wchar_t url[512];
        utf8_to_wbuf(g_push_ntfy[0] ? g_push_ntfy : "https://ntfy.sh/", url, 512);
        g_prompt_ok_label = L"Use it";
        BOOL ok = prompt_text(L"ntfy topic", L"Its address: https://ntfy.sh/<a long, private topic name>, or your own server. Subscribe in the ntfy app.", url, 512);
        g_prompt_ok_label = NULL;
        if (!ok || wcsncmp(url, L"http", 4)) break;
        char *u = wide_to_utf8(url);
        u8_set(g_push_ntfy, sizeof g_push_ntfy, u ? u : "");
        free(u);
        g_push_service = 1;
        save_index();
        break;
    }
    case M_TG: {
        wchar_t tok[200] = L"", chat[64];
        utf8_to_wbuf(g_push_tg_chat, chat, 64);
        g_prompt_ok_label = L"Next";
        g_prompt_secret = TRUE;
        BOOL ok = prompt_text(L"Telegram bot token", L"From @BotFather (123456:ABC...). It's stored sealed for your Windows account.", tok, 200);
        g_prompt_secret = FALSE;
        if (ok && tok[0]) ok = prompt_text(L"Your Telegram chat id", L"Message your bot, then find the chat id (e.g. with @userinfobot).", chat, 64);
        g_prompt_ok_label = NULL;
        if (!ok || !tok[0] || !chat[0]) break;
        char *t8 = wide_to_utf8(tok), *c8 = wide_to_utf8(chat);
        free(g_push_tg_sealed);
        g_push_tg_sealed = t8 ? pl_protect(t8) : NULL;
        if (t8) { memset(t8, 0, strlen(t8)); free(t8); }
        u8_set(g_push_tg_chat, sizeof g_push_tg_chat, c8 ? c8 : "");
        free(c8);
        g_push_service = 2;
        save_index();
        break;
    }
    case M_OFF: g_push_service = 0; save_index(); break;
    case M_NEEDS: g_push_needs = !g_push_needs; save_index(); break;
    case M_DONE: g_push_done = !g_push_done; save_index(); break;
    case M_FAIL: g_push_fail = !g_push_fail; save_index(); break;
    case M_AWAY: g_push_away_only = !g_push_away_only; save_index(); break;
    case M_TEST: push_send("c3code", "Test notification: phone notifications work.", "bell", TRUE); break;
    case M_QUIET: {   /* "22:00-08:00"; empty: none */
        wchar_t q[32];
        utf8_to_wbuf(g_push_quiet, q, 32);
        g_prompt_ok_label = L"Set";
        BOOL ok = prompt_text(L"Quiet hours", L"From-to, 24-hour (22:00-08:00); empty for none. In them, pushes wait for one digest at the end.", q, 32);
        g_prompt_ok_label = NULL;
        if (!ok) break;
        char *q8 = wide_to_utf8(q);
        if (q8 && (!*q8 || quiet_hours_valid(q8))) { snprintf(g_push_quiet, sizeof g_push_quiet, "%s", q8); save_index(); }
        else MessageBoxW(g_hwnd, L"That isn't a range like 22:00-08:00.", APP_TITLE, MB_ICONWARNING | MB_OK);
        free(q8);
        break;
    }
    case M_QUIET_URGENT: g_push_quiet_urgent = !g_push_quiet_urgent; save_index(); break;
    }
}

static void push_settings_save(cJSON *st)
{
    cJSON_AddNumberToObject(st, "push_service", g_push_service);
    cJSON_AddStringToObject(st, "push_ntfy", g_push_ntfy);
    if (g_push_tg_sealed) cJSON_AddStringToObject(st, "push_tg_token", g_push_tg_sealed);   /* sealed, never plain */
    cJSON_AddStringToObject(st, "push_tg_chat", g_push_tg_chat);
    if (g_push_tg_api[0]) cJSON_AddStringToObject(st, "push_tg_api", g_push_tg_api);
    cJSON_AddBoolToObject(st, "push_needs", g_push_needs);
    cJSON_AddBoolToObject(st, "push_done", g_push_done);
    cJSON_AddBoolToObject(st, "push_fail", g_push_fail);
    cJSON_AddBoolToObject(st, "push_away_only", g_push_away_only);
    cJSON_AddStringToObject(st, "push_quiet", g_push_quiet);
    cJSON_AddBoolToObject(st, "push_quiet_urgent", g_push_quiet_urgent);
}

static void push_settings_load(const cJSON *st)
{
    const cJSON *v;
    if ((v = cJSON_GetObjectItemCaseSensitive(st, "push_service")) && cJSON_IsNumber(v)) g_push_service = v->valueint >= 0 && v->valueint <= 2 ? v->valueint : 0;
    if (jstr(st, "push_ntfy")) u8_set(g_push_ntfy, sizeof g_push_ntfy, jstr(st, "push_ntfy"));
    if (jstr(st, "push_tg_token")) {   /* kept only if it really is sealed for this account: never a plain token */
        char *plain = pl_unprotect(jstr(st, "push_tg_token"));
        free(g_push_tg_sealed);
        g_push_tg_sealed = plain ? xstrdup(jstr(st, "push_tg_token")) : NULL;
        if (plain) { memset(plain, 0, strlen(plain)); free(plain); }
    }
    if (jstr(st, "push_tg_chat")) u8_set(g_push_tg_chat, sizeof g_push_tg_chat, jstr(st, "push_tg_chat"));
    if (jstr(st, "push_tg_api")) u8_set(g_push_tg_api, sizeof g_push_tg_api, jstr(st, "push_tg_api"));
    if ((v = cJSON_GetObjectItemCaseSensitive(st, "push_needs")) && cJSON_IsBool(v)) g_push_needs = cJSON_IsTrue(v);
    if ((v = cJSON_GetObjectItemCaseSensitive(st, "push_done")) && cJSON_IsBool(v)) g_push_done = cJSON_IsTrue(v);
    if ((v = cJSON_GetObjectItemCaseSensitive(st, "push_fail")) && cJSON_IsBool(v)) g_push_fail = cJSON_IsTrue(v);
    if ((v = cJSON_GetObjectItemCaseSensitive(st, "push_away_only")) && cJSON_IsBool(v)) g_push_away_only = cJSON_IsTrue(v);
    if (jstr(st, "push_quiet") && quiet_hours_valid(jstr(st, "push_quiet"))) snprintf(g_push_quiet, sizeof g_push_quiet, "%s", jstr(st, "push_quiet"));
    if ((v = cJSON_GetObjectItemCaseSensitive(st, "push_quiet_urgent")) && cJSON_IsBool(v)) g_push_quiet_urgent = cJSON_IsTrue(v);
}

SETTINGS_HOOK(k_sh_push, push_settings_save, push_settings_load)
static void mi_push_run(const MenuCtx *c) { (void)c; push_menu(); }
MENU_ITEM(k_mi_push, MENU_SETTINGS, 49, L"Phone notifications\x2026", NULL, NULL, NULL, NULL, mi_push_run)
static void cmd_push_run(Thread *t) { (void)t; push_menu(); }
CMD(k_cmd_push, 61, L"Phone notifications\x2026", L"ntfy or Telegram, when a thread needs you or finishes", NULL, NULL, NULL, NULL, cmd_push_run)
