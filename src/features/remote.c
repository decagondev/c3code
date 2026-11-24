/* c3code: features/remote.c. Remote access: a small web page, served by c3code itself, to follow threads, send
 * messages, answer approvals and stop turns from a phone or another computer. Off by default; this machine only unless
 * "allow from my network" is on; every request needs the access token. No TLS: across the internet, use a private
 * network (Tailscale, WireGuard). HTTP text handling is core/http; sockets are the platform's. */
#include "app/c3.h"
#include "qrcodegen.h"
#include "features/remote_page.h"

static PlSock *g_listener;
static volatile int g_srv_gen;

typedef struct { HttpReq r; char *body; char *resp; size_t resp_len; PlSem *done; } RemoteJob;

static void token_new(void) { unsigned char b[16]; pl_random(b, sizeof b); for (int i = 0; i < 16; i++) snprintf(g_remote_token + i * 2, 3, "%02x", b[i]); }

static char *json_reply(int status, cJSON *o, size_t *n)
{
    char *s = cJSON_PrintUnformatted(o);
    char *r = http_response(status, "application/json; charset=utf-8", s ? s : "{}", s ? strlen(s) : 2, n);
    if (s) cJSON_free(s);
    cJSON_Delete(o);
    return r;
}
static char *json_error(int status, const char *msg, size_t *n) { cJSON *o = cJSON_CreateObject(); cJSON_AddStringToObject(o, "error", msg); return json_reply(status, o, n); }

static void remote_main(void *arg)   /* main thread: answer one API request from the threads as they are */
{
    RemoteJob *j = arg;
    const HttpReq *r = &j->r;
    cJSON *in = j->body ? cJSON_Parse(j->body) : NULL;
    char idq[24];
    int id = http_query_get(r->query, "id", idq, sizeof idq) ? atoi(idq) : in ? (int)cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(in, "id")) : 0;
    Thread *t = id ? thread_by_id(id) : NULL;
    if (!strcmp(r->path, "/api/threads")) {
        cJSON *a = cJSON_CreateArray();
        for (int i = 0; i < g_nthreads; i++) {
            Thread *x = g_threads[i];
            if (x->archived || x->scratch_for || (!x->has_messages && x != g_cur)) continue;
            cJSON *o = cJSON_CreateObject();
            cJSON_AddNumberToObject(o, "id", x->id);
            cJSON_AddStringToObject(o, "title", x->title);
            cJSON_AddStringToObject(o, "agent", k_prov_names_a[x->provider]);
            cJSON_AddStringToObject(o, "folder", x->folder);
            cJSON_AddBoolToObject(o, "busy", x->session.busy);
            cJSON_AddBoolToObject(o, "waiting", x->session.approval_id != NULL);
            cJSON_AddNumberToObject(o, "updated", (double)x->updated);
            cJSON_AddItemToArray(a, o);
        }
        j->resp = json_reply(200, a, &j->resp_len);
    } else if (!strcmp(r->method, "POST") && !strcmp(r->path, "/api/new")) {   /* a thread in a folder on this computer */
        const char *f = in ? jstr(in, "folder") : NULL;
        wchar_t wf[MAX_PATH];
        utf8_to_wbuf(f ? f : "", wf, MAX_PATH);
        DWORD at = f && *f ? GetFileAttributesW(wf) : INVALID_FILE_ATTRIBUTES;
        const char *agent = in ? jstr(in, "agent") : NULL;
        int prov = g_cur ? g_cur->provider : PROV_CLAUDE;
        for (int p = 0; agent && p < PROV_COUNT; p++) if (!_stricmp(agent, k_prov_names_a[p])) prov = p;
        Thread *n = at != INVALID_FILE_ATTRIBUTES && (at & FILE_ATTRIBUTE_DIRECTORY) ? thread_new(wf, g_cur ? g_cur->mode : 0, prov) : NULL;
        if (!n) j->resp = json_error(400, "that folder doesn't exist on this computer", &j->resp_len);
        else { n->has_messages = TRUE; save_index(); invalidate_chrome(); cJSON *o = cJSON_CreateObject(); cJSON_AddNumberToObject(o, "id", n->id); j->resp = json_reply(200, o, &j->resp_len); }
    } else if (!t) {
        j->resp = json_error(404, "no such thread", &j->resp_len);
    } else if (!strcmp(r->path, "/api/thread")) {
        cJSON *o = cJSON_CreateObject();
        cJSON_AddNumberToObject(o, "id", t->id);
        cJSON_AddStringToObject(o, "title", t->title);
        cJSON_AddBoolToObject(o, "busy", t->session.busy);
        char *md = thread_to_markdown_range(t, t->nevents > 40 ? t->nevents - 40 : 0, -1, FALSE);
        cJSON_AddStringToObject(o, "markdown", md ? md : "");
        free(md);
        if (t->session.approval_id) {
            cJSON *ap = cJSON_AddObjectToObject(o, "approval");
            cJSON_AddStringToObject(ap, "text", t->session.approval_text ? t->session.approval_text : "");
            cJSON_AddBoolToObject(ap, "file", t->session.approval_file);
            cJSON_AddBoolToObject(ap, "question", t->session.q_kind != 0);
            cJSON_AddBoolToObject(ap, "always", t->provider != PROV_CLAUDE && !t->session.q_kind);
        }
        j->resp = json_reply(200, o, &j->resp_len);
    } else if (!strcmp(r->path, "/api/actions")) {   /* what can be started from the page: recipes, the spec */
        cJSON *o = cJSON_CreateObject(), *a = cJSON_AddArrayToObject(o, "actions");
        SpecInfo si;
        if (spec_read(WT(t->folder), &si) && si.next_line) {
            char lab[500];
            snprintf(lab, sizeof lab, "Next spec item (%d of %d done): %.300s", si.done, si.total, si.next);
            cJSON *x = cJSON_CreateObject(); cJSON_AddStringToObject(x, "id", "spec_next"); cJSON_AddStringToObject(x, "label", lab); cJSON_AddItemToArray(a, x);
            x = cJSON_CreateObject(); cJSON_AddStringToObject(x, "id", "spec_loop"); cJSON_AddStringToObject(x, "label", "Work through the spec (loop)"); cJSON_AddItemToArray(a, x);
        }
        if (!g_nrecipes) recipes_load();
        for (int k = 0; k < g_nrecipes; k++) {
            char id[24], lab[160];
            snprintf(id, sizeof id, "recipe:%d", k);
            snprintf(lab, sizeof lab, "Recipe: %s", g_recipes[k].name);
            cJSON *x = cJSON_CreateObject();
            cJSON_AddStringToObject(x, "id", id);
            cJSON_AddStringToObject(x, "label", lab);
            cJSON_AddBoolToObject(x, "needs_text", g_recipes[k].prompt && strstr(g_recipes[k].prompt, "{{task}}") != NULL);
            cJSON_AddItemToArray(a, x);
        }
        j->resp = json_reply(200, o, &j->resp_len);
    } else if (!strcmp(r->method, "POST") && !strcmp(r->path, "/api/action")) {
        const char *act = in ? jstr(in, "action") : NULL, *text = in ? jstr(in, "text") : NULL;
        if (!act) j->resp = json_error(400, "no action", &j->resp_len);
        else if (t->session.busy && strncmp(act, "recipe:", 7)) j->resp = json_error(409, "the agent is still working: wait, or stop it", &j->resp_len);
        else {
            if (!strcmp(act, "spec_next")) spec_send_next(t);
            else if (!strcmp(act, "spec_loop")) spec_loop_start(t);
            else if (!strncmp(act, "recipe:", 7)) recipe_run_with(atoi(act + 7), t, text ? text : "");
            cJSON *o = cJSON_CreateObject(); cJSON_AddBoolToObject(o, "ok", 1);
            j->resp = json_reply(200, o, &j->resp_len);
        }
    } else if (!strcmp(r->method, "POST") && !strcmp(r->path, "/api/send")) {
        const char *text = in ? jstr(in, "text") : NULL;
        if (!text || !*text) j->resp = json_error(400, "no text", &j->resp_len);
        else { BOOL ok = send_text(t, text, NULL, NULL); cJSON *o = cJSON_CreateObject(); cJSON_AddBoolToObject(o, "ok", ok); j->resp = json_reply(200, o, &j->resp_len); }
    } else if (!strcmp(r->method, "POST") && !strcmp(r->path, "/api/approve")) {
        int choice = in ? (int)cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(in, "choice")) : -1;
        if (choice < 0 || choice > 2 || !t->session.approval_id) j->resp = json_error(400, "nothing to approve", &j->resp_len);
        else { approval_answer(t, choice); cJSON *o = cJSON_CreateObject(); cJSON_AddBoolToObject(o, "ok", 1); j->resp = json_reply(200, o, &j->resp_len); }
    } else if (!strcmp(r->method, "POST") && !strcmp(r->path, "/api/stop")) {
        if (t->session.busy) interrupt_turn(t);
        cJSON *o = cJSON_CreateObject(); cJSON_AddBoolToObject(o, "ok", 1); j->resp = json_reply(200, o, &j->resp_len);
    } else j->resp = json_error(404, "unknown request", &j->resp_len);
    cJSON_Delete(in);
    pl_sem_post(j->done);
}

static void remote_client(void *arg)   /* a background thread per connection: read, check, answer, close */
{
    PlSock *c = arg;
    size_t cap = 65536, len = 0;
    char *buf = malloc(cap + 1);
    HttpReq r;
    int st = 0;
    while (st == 0) {
        if (len == cap) { if (cap >= (2u << 20)) { st = -1; break; } cap *= 2; buf = realloc(buf, cap + 1); }
        int n = pl_sock_recv(c, buf + len, (int)(cap - len), 5000);
        if (n <= 0) { st = -1; break; }
        len += (size_t)n;
        st = http_parse(buf, len, &r);
    }
    char *resp = NULL;
    size_t rl = 0;
    if (st == 1) {
        char qt[96];
        const char *given = r.token[0] ? r.token : (http_query_get(r.query, "t", qt, sizeof qt) ? qt : "");
        BOOL ok = http_token_equal(given, g_remote_token);
        if (!strcmp(r.path, "/") || !strcmp(r.path, "/index.html")) {
            if (ok) resp = http_response(200, "text/html; charset=utf-8", k_remote_page, sizeof k_remote_page - 1, &rl);
            else { static const char no[] = "<!doctype html><meta name=viewport content=\"width=device-width\"><p style=\"font:16px system-ui;padding:20px\">"
                   "Open the link shown in c3code (Ctrl+K &gt; Remote access): it carries the access token.</p>";
                   resp = http_response(401, "text/html; charset=utf-8", no, sizeof no - 1, &rl); }
        } else if (!ok) resp = json_error(401, "wrong or missing access token", &rl);
        else if (!strncmp(r.path, "/api/", 5)) {
            RemoteJob *j = calloc(1, sizeof *j);
            j->r = r;
            j->r.body = NULL;
            if (r.body_len) { j->body = malloc(r.body_len + 1); memcpy(j->body, r.body, r.body_len); j->body[r.body_len] = 0; }
            j->done = pl_sem_new();
            if (pl_post_main(remote_main, j)) { pl_sem_wait(j->done); resp = j->resp; rl = j->resp_len; }
            pl_sem_free(j->done);
            free(j->body);
            free(j);
        } else resp = json_error(404, "not found", &rl);
    } else if (st == -1 && len) resp = http_response(400, "text/plain", "bad request", 11, &rl);
    if (resp) { pl_sock_send(c, resp, rl); free(resp); }
    free(buf);
    pl_sock_close(c);
}

static void remote_loop(void *arg)   /* accept until the listener is closed */
{
    int gen = (int)(intptr_t)arg;
    PlSock *l = g_listener;
    PlSock *c;
    while (gen == g_srv_gen && (c = pl_tcp_accept(l))) {
        if (gen != g_srv_gen) { pl_sock_close(c); break; }
        pl_thread_start(remote_client, c);
    }
}

static void remote_stop(void)
{
    if (!g_listener) return;
    g_srv_gen++;
    PlSock *l = g_listener;
    g_listener = NULL;
    pl_sock_close(l);   /* wakes the accept */
}

static BOOL remote_start(void)
{
    remote_stop();
    if (!g_remote_token[0]) { token_new(); save_index(); }
    char err[160];
    g_listener = pl_tcp_listen(g_remote_port, g_remote_lan, err, sizeof err);
    if (!g_listener) {
        wchar_t w[300], *we = utf8_to_wide(err);
        _snwprintf(w, 299, L"Remote access couldn't start: %ls", we ? we : L"");
        free(we);
        MessageBoxW(g_hwnd, w, APP_TITLE, MB_ICONWARNING | MB_OK);
        return FALSE;
    }
    pl_thread_start(remote_loop, (void *)(intptr_t)++g_srv_gen);
    return TRUE;
}

void remote_autostart(void) { if (g_remote_on && !remote_start()) g_remote_on = FALSE; }

/* ---- the link as a QR code (vendor/qrcodegen.c), to scan with a phone ---- */

static char g_qr_link[300];
static BOOL g_qr_lan;
static HWND g_qrwin;
enum { QB_COPY = 481, QB_OFF, QB_CLOSE };

static LRESULT CALLBACK qr_proc(HWND h, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg) {
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(h, &ps);
        RECT rc;
        GetClientRect(h, &rc);
        FillRect(dc, &rc, g_br_bg);
        uint8_t qr[qrcodegen_BUFFER_LEN_MAX], tmp[qrcodegen_BUFFER_LEN_MAX];
        if (qrcodegen_encodeText(g_qr_link, tmp, qr, qrcodegen_Ecc_MEDIUM, qrcodegen_VERSION_MIN, qrcodegen_VERSION_MAX, qrcodegen_Mask_AUTO, true)) {
            int n = qrcodegen_getSize(qr), quiet = 4, side = S(260), cell = side / (n + 2 * quiet);
            if (cell < 2) cell = 2;
            int total = cell * (n + 2 * quiet), x0 = (rc.right - total) / 2, y0 = S(16);
            RECT bg = { x0, y0, x0 + total, y0 + total };
            FillRect(dc, &bg, GetStockObject(WHITE_BRUSH));   /* the white border phones need */
            for (int y = 0; y < n; y++)
                for (int x = 0; x < n; x++)
                    if (qrcodegen_getModule(qr, x, y)) { RECT m = { x0 + (x + quiet) * cell, y0 + (y + quiet) * cell, x0 + (x + quiet + 1) * cell, y0 + (y + quiet + 1) * cell }; FillRect(dc, &m, GetStockObject(BLACK_BRUSH)); }
            wchar_t *wl = utf8_to_wide(g_qr_link), line[600];
            RECT tr = { S(16), y0 + total + S(12), rc.right - S(16), y0 + total + S(36) };
            draw_text(dc, wl ? wl : L"", &tr, g_ui_font, C_TEXT, DT_CENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
            free(wl);
            _snwprintf(line, 599, L"%ls Anyone with the link can use your agents: keep it private (no encryption; over the internet, use Tailscale or WireGuard).",
                       g_qr_lan ? L"Scan it with your phone (same network)." : L"Only this computer can connect: settings menu > Remote access: allow from my network.");
            RECT nr = { S(16), tr.bottom + S(4), rc.right - S(16), tr.bottom + S(60) };
            draw_text(dc, line, &nr, g_small_font, C_DIM, DT_CENTER | DT_WORDBREAK);
        }
        EndPaint(h, &ps);
        return 0;
    }
    case WM_DRAWITEM: { const DRAWITEMSTRUCT *d = (const DRAWITEMSTRUCT *)lp; if (d->CtlType == ODT_BUTTON) { draw_button(d); return TRUE; } return FALSE; }
    case WM_COMMAND:
        if (LOWORD(wp) == QB_COPY) { pl_clipboard_set(g_qr_link); wcscpy(g_flash, L"The remote access link is on the clipboard"); g_flash_tick = GetTickCount(); }
        else if (LOWORD(wp) == QB_OFF) { remote_stop(); g_remote_on = FALSE; save_index(); wcscpy(g_flash, L"Remote access is off"); g_flash_tick = GetTickCount(); DestroyWindow(h); }
        else if (LOWORD(wp) == QB_CLOSE) DestroyWindow(h);
        InvalidateRect(g_hwnd, &g_rc_status, FALSE);
        return 0;
    case WM_CLOSE: DestroyWindow(h); return 0;
    case WM_DESTROY: g_qrwin = NULL; return 0;
    }
    return DefWindowProcW(h, msg, wp, lp);
}

static void qr_window(void)
{
    if (g_qrwin) DestroyWindow(g_qrwin);
    WNDCLASSEXW wc = { 0 };
    wc.cbSize = sizeof wc; wc.lpfnWndProc = qr_proc; wc.hInstance = GetModuleHandleW(NULL);
    wc.hCursor = LoadCursorW(NULL, (LPCWSTR)IDC_ARROW); wc.lpszClassName = L"C3RemoteQR";
    RegisterClassExW(&wc);
    RECT pr;
    GetWindowRect(g_hwnd, &pr);
    int W = S(560), H = S(490);
    g_qrwin = CreateWindowExW(0, L"C3RemoteQR", L"Remote access", WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU, pr.left + (pr.right - pr.left - W) / 2,
                              pr.top + S(60), W, H, g_hwnd, NULL, GetModuleHandleW(NULL), NULL);
    dark_titlebar(g_qrwin);
    static const wchar_t *labels[3] = { L"Copy link", L"Turn off", L"Close" };
    RECT rc;
    GetClientRect(g_qrwin, &rc);
    int bw = S(110), gap = S(10), x = (rc.right - 3 * bw - 2 * gap) / 2;
    for (int k = 0; k < 3; k++) {
        HWND b = CreateWindowExW(0, L"BUTTON", labels[k], WS_CHILD | WS_VISIBLE | BS_OWNERDRAW, x + k * (bw + gap), rc.bottom - S(46), bw, S(32),
                                 g_qrwin, (HMENU)(INT_PTR)(QB_COPY + k), GetModuleHandleW(NULL), NULL);
        SetWindowSubclass(b, button_proc, 90 + k, 0);
    }
    ShowWindow(g_qrwin, SW_SHOWNORMAL);
    SetForegroundWindow(g_qrwin);
}

static void remote_dialog(void)   /* turn it on, or show the link, copy it, turn it off */
{
    if (!g_remote_on) {
        if (MessageBoxW(g_hwnd, L"Turn on remote access?\n\nc3code serves a page where you can follow your threads, send messages, answer approvals and "
                        L"stop turns from a browser. It needs the access token in the link you'll be shown.\n\nAt first only this computer can "
                        L"connect; to use your phone, also turn on \"Remote access: allow from my network\" in the settings menu.",
                        APP_TITLE, MB_ICONQUESTION | MB_OKCANCEL) != IDOK) return;
        g_remote_on = TRUE;
        if (!remote_start()) { g_remote_on = FALSE; return; }
        save_index();
    }
    char lan[64] = "", link[300];
    BOOL has_lan = g_remote_lan && pl_lan_address(lan, sizeof lan);
    snprintf(link, sizeof link, "http://%s:%d/?t=%s", has_lan ? lan : "127.0.0.1", g_remote_port, g_remote_token);
    snprintf(g_qr_link, sizeof g_qr_link, "%s", link);
    g_qr_lan = has_lan;
    qr_window();   /* the link as a QR code to scan, with Copy and Turn off */
    InvalidateRect(g_hwnd, &g_rc_status, FALSE);
}

static void remote_new_token(void)   /* anyone who had the old link loses access */
{
    token_new();
    save_index();
    wcscpy(g_flash, L"A new access token: old links stop working");
    g_flash_tick = GetTickCount();
    InvalidateRect(g_hwnd, &g_rc_status, FALSE);
}

/* ---- its menu items and commands ---- */

static BOOL mi_remote_checked(const MenuCtx *c) { (void)c; return g_remote_on; }
static void mi_remote_run(const MenuCtx *c) { (void)c; remote_dialog(); }
MENU_ITEM(k_mi_remote, MENU_SETTINGS, 115, L"Remote access\x2026", NULL, NULL, NULL, mi_remote_checked, mi_remote_run)
static BOOL mi_remote_lan_checked(const MenuCtx *c) { (void)c; return g_remote_lan; }
static void mi_remote_lan_run(const MenuCtx *c) { (void)c; g_remote_lan = !g_remote_lan; save_index(); if (g_remote_on) remote_start(); }
MENU_ITEM(k_mi_remote_lan, MENU_SETTINGS, 116, L"Remote access: allow from my network", NULL, NULL, NULL, mi_remote_lan_checked, mi_remote_lan_run)

static void cmd_remote_run(Thread *t) { (void)t; remote_dialog(); }
CMD(k_cmd_remote, 58, L"Remote access\x2026", L"follow and answer your agents from a phone or browser", NULL, NULL, NULL, NULL, cmd_remote_run)
static BOOL cmd_remote_tok_when(Thread *t) { (void)t; return g_remote_token[0] != 0; }
static void cmd_remote_tok_run(Thread *t) { (void)t; remote_new_token(); }
CMD(k_cmd_remote_tok, 59, L"Remote access: new access token", L"old links stop working", NULL, NULL, NULL, cmd_remote_tok_when, cmd_remote_tok_run)
