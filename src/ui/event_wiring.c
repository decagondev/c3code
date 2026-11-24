#include "app/c3.h"

/* this file's own functions */
static void on_recorded(const Event *e, void *ctx);
static void on_changed(const Event *e, void *ctx);
static void on_approval(const Event *e, void *ctx);
static void on_attention(const Event *e, void *ctx);
static void on_turn_done(const Event *e, void *ctx);
static void on_stream(const Event *e, void *ctx);
static void on_closing(const Event *e, void *ctx);

/* c3code: ui/event_wiring.c. Part of the single translation unit built from src/main.c (see ARCHITECTURE.md). */

/* ---------- the Win32 UI listening to the core (core/events.h) ---------- */

static void on_recorded(const Event *e, void *ctx)   /* draw a stored event in its thread's transcript */
{
    (void)ctx;
    Thread *t = thread_by_id(e->thread);
    const cJSON *j = e->data;
    if (!t || !t->view.edit || !j) return;
    g_output = t->view.edit;
    out_begin();
    const char *c3 = jstr(j, "c3");
    if (c3 && !strcmp(c3, "user")) g_out_at_bottom = TRUE;   /* your own message: follow it */
    render_logged(t, j);
    out_end();
}

static void on_changed(const Event *e, void *ctx)
{
    (void)ctx;
    Thread *t = thread_by_id(e->thread);
    if (t && t == g_cur) { update_controls(); update_attach_ui(); }
    invalidate_chrome();
}

static void on_approval(const Event *e, void *ctx)
{
    (void)ctx;
    Thread *t = thread_by_id(e->thread);
    if (t && t == g_cur) update_approval_ui();
    invalidate_chrome();
}

static void on_attention(const Event *e, void *ctx)
{
    (void)ctx;
    Thread *t = thread_by_id(e->thread);
    if (!t || !e->text) return;
    if (t != g_cur) t->unread = TRUE;
    if (GetForegroundWindow() != g_hwnd) {   /* flash the taskbar button */
        FLASHWINFO fi = { sizeof fi, g_hwnd, FLASHW_TRAY | FLASHW_TIMERNOFG, 0, 0 };
        FlashWindowEx(&fi);
    }
    wchar_t *what = utf8_to_wide(e->text);
    set_notice(t, what ? what : L"needs you");
    desktop_notify(t, what ? what : L"needs you", e->data ? (const char *)e->data : "");
    free(what);
}

static void on_turn_done(const Event *e, void *ctx)
{
    (void)ctx;
    Thread *t = thread_by_id(e->thread);
    if (t) notify_done(t);
}

static void on_stream(const Event *e, void *ctx)   /* the reply being written, drawn as a live draft */
{
    (void)ctx;
    Thread *t = thread_by_id(e->thread);
    if (!t || !e->text) return;
    if (!strcmp(e->text, "begin")) draft_begin(t);
    else if (!strcmp(e->text, "append")) draft_append(t, (const char *)e->data);
    else if (!strcmp(e->text, "commit")) draft_commit(t);
    else if (!strcmp(e->text, "discard")) draft_discard(t);
}

static void on_closing(const Event *e, void *ctx)
{
    (void)ctx;
    Thread *t = thread_by_id(e->thread);
    if (t && t->view.edit) { DestroyWindow(t->view.edit); t->view.edit = NULL; }
}

static void on_sent(const Event *e, void *ctx)   /* the message box's history; the first message drops the welcome text */
{
    (void)ctx;
    Thread *t = thread_by_id(e->thread);
    if (!t) return;
    if (e->text && *e->text) hist_add(t, e->text);
    if (e->data) thread_render_all(t);
}

void ui_events_init(void)
{
    ev_subscribe(EV_SENT, on_sent, NULL);
    ev_subscribe(EV_CLOSING, on_closing, NULL);
    ev_subscribe(EV_STREAM, on_stream, NULL);
    ev_subscribe(EV_RECORDED, on_recorded, NULL);
    ev_subscribe(EV_CHANGED, on_changed, NULL);
    ev_subscribe(EV_APPROVAL, on_approval, NULL);
    ev_subscribe(EV_ATTENTION, on_attention, NULL);
    ev_subscribe(EV_TURN_DONE, on_turn_done, NULL);
}
