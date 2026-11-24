/* c3: a terminal client for c3code-server (Linux, macOS, any POSIX terminal).
 *   c3 connect <link>                 the link c3code-server printed (it carries the token); saved for next time
 *   c3 list                           threads: id, agent, state, title
 *   c3 new <folder> [--agent A] [--mode plan]
 *   c3 send <id> <message...>         send, then follow the reply until the turn ends
 *   c3 chat <id>                      type, watch the reply, repeat (an empty line or Ctrl+D ends)
 *   c3 show <id> | watch <id> | stop <id> | approve <id> yes|always|no
 * The link can also come from C3_SERVER. Approvals: asked at the prompt when interactive; otherwise send / watch stop
 * with exit code 3 and say what needs approval (then: c3 approve, c3 watch). */
#define _POSIX_C_SOURCE 200809L
#include "core/http.h"
#include "platform/platform.h"
#include "cJSON.h"
#include "tui/app.h"
#include "tui/widgets.h"
#include "tui/md_term.h"
#include "tui/main_screen.h"
#include "client/engine_http.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/stat.h>
#include <time.h>

static char g_host[256], g_token[128];
static int g_port;

static int die(const char *m) { fprintf(stderr, "c3: %s\n", m); return 1; }

static void config_path(char *out, size_t cap) { const char *h = getenv("HOME"); snprintf(out, cap, "%s/.config/c3code/client.json", h ? h : "."); }

static int load_server(void)   /* C3_SERVER, else the saved link */
{
    const char *link = getenv("C3_SERVER");
    char saved[600] = "";
    if (!link || !*link) {
        char p[700];
        config_path(p, sizeof p);
        FILE *f = fopen(p, "rb");
        if (f) {
            char buf[2000];
            size_t n = fread(buf, 1, sizeof buf - 1, f);
            buf[n] = 0;
            fclose(f);
            cJSON *j = cJSON_Parse(buf);
            const cJSON *l = cJSON_GetObjectItemCaseSensitive(j, "link");
            if (cJSON_IsString(l)) snprintf(saved, sizeof saved, "%s", l->valuestring);
            cJSON_Delete(j);
        }
        link = saved;
    }
    if (!*link) return 0;
    return http_parse_url(link, g_host, sizeof g_host, &g_port, g_token, sizeof g_token);
}

static cJSON *api(const char *method, const char *path, cJSON *body, int *status)   /* JSON in, JSON out */
{
    char err[200];
    char *b = body ? cJSON_PrintUnformatted(body) : NULL;
    int st = 0;
    char *o = http_request(g_host, g_port, method, path, g_token, b, &st, err, sizeof err);
    free(b);
    if (status) *status = st;
    if (!o) { fprintf(stderr, "c3: can't reach the server (%s)\n", err); return NULL; }
    cJSON *j = cJSON_Parse(o);
    if (st >= 400) {
        const cJSON *e = cJSON_GetObjectItemCaseSensitive(j, "error");
        fprintf(stderr, "c3: %s\n", cJSON_IsString(e) ? e->valuestring : st == 401 ? "the server refused the token: c3 connect <link>" : o);
        cJSON_Delete(j);
        j = NULL;
    }
    free(o);
    return j;
}

static void nap(int ms) { struct timespec ts = { ms / 1000, (long)(ms % 1000) * 1000000L }; nanosleep(&ts, NULL); }

/* Follow a thread by polling (servers without /api/events): print what's new until the turn ends (0), or until it needs
 * approval and nobody's at a terminal (3). */
static int follow_poll(int id, size_t *shown)
{
    char path[64];
    snprintf(path, sizeof path, "/api/thread?id=%d", id);
    int idle_seen = 0;
    for (;;) {
        int st;
        cJSON *t = api("GET", path, NULL, &st);
        if (!t) return 1;
        const cJSON *md = cJSON_GetObjectItemCaseSensitive(t, "markdown"), *ap = cJSON_GetObjectItemCaseSensitive(t, "approval");
        if (cJSON_IsString(md)) {
            size_t L = strlen(md->valuestring);
            if (L > *shown) { fputs(md->valuestring + *shown, stdout); fflush(stdout); *shown = L; }
            else if (L < *shown) *shown = L;   /* redrawn shorter: carry on from there */
        }
        if (ap) {
            const cJSON *tx = cJSON_GetObjectItemCaseSensitive(ap, "text");
            printf("\n[needs approval] %s\n", cJSON_IsString(tx) ? tx->valuestring : "");
            if (!isatty(0)) { cJSON_Delete(t); return 3; }
            printf("[y]es, [a]lways, [n]o? ");
            fflush(stdout);
            char line[16] = "";
            if (!fgets(line, sizeof line, stdin)) { cJSON_Delete(t); return 3; }
            int choice = line[0] == 'a' ? 1 : line[0] == 'n' ? 2 : 0;
            cJSON *b = cJSON_CreateObject();
            cJSON_AddNumberToObject(b, "id", id);
            cJSON_AddNumberToObject(b, "choice", choice);
            cJSON_Delete(api("POST", "/api/approve", b, NULL));
            cJSON_Delete(b);
        } else if (cJSON_IsFalse(cJSON_GetObjectItemCaseSensitive(t, "busy"))) {
            if (++idle_seen >= 2) { cJSON_Delete(t); printf("\n"); return 0; }   /* idle twice in a row: done */
        } else idle_seen = 0;
        cJSON_Delete(t);
        nap(500);
    }
}

/* One look at the thread: print what's new; answer an approval if someone's at the terminal.
 * 0: idle, 1: working, 3: needs approval and no one can answer, -1: error. */
static int refresh(int id, size_t *shown)
{
    char path[64];
    snprintf(path, sizeof path, "/api/thread?id=%d", id);
    cJSON *t = api("GET", path, NULL, NULL);
    if (!t) return -1;
    const cJSON *md = cJSON_GetObjectItemCaseSensitive(t, "markdown"), *ap = cJSON_GetObjectItemCaseSensitive(t, "approval");
    if (cJSON_IsString(md)) {
        size_t L = strlen(md->valuestring);
        if (L > *shown) { fputs(md->valuestring + *shown, stdout); fflush(stdout); *shown = L; }
        else if (L < *shown) *shown = L;
    }
    int state = cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(t, "busy")) ? 1 : 0;
    if (ap) {
        const cJSON *tx = cJSON_GetObjectItemCaseSensitive(ap, "text");
        printf("\n[needs approval] %s\n", cJSON_IsString(tx) ? tx->valuestring : "");
        state = 3;
        if (isatty(0)) {
            printf("[y]es, [a]lways, [n]o? ");
            fflush(stdout);
            char line[16] = "";
            if (fgets(line, sizeof line, stdin)) {
                cJSON *b = cJSON_CreateObject();
                cJSON_AddNumberToObject(b, "id", id);
                cJSON_AddNumberToObject(b, "choice", line[0] == 'a' ? 1 : line[0] == 'n' ? 2 : 0);
                cJSON_Delete(api("POST", "/api/approve", b, NULL));
                cJSON_Delete(b);
                state = 1;   /* answered: it carries on */
            }
        }
    }
    cJSON_Delete(t);
    return state;
}

typedef struct { int id, rc; size_t *shown; } FollowCtx;
static int on_event(void *vctx, const char *data)   /* a live event: if it's about our thread, look again */
{
    FollowCtx *f = vctx;
    cJSON *e = cJSON_Parse(data);
    const char *type = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(e, "type"));
    const cJSON *idv = cJSON_GetObjectItemCaseSensitive(e, "id");
    int ours = type && (!strcmp(type, "ready") || !strcmp(type, "lost") || (cJSON_IsNumber(idv) && idv->valueint == f->id));
    cJSON_Delete(e);
    if (!ours) return 1;
    int st = refresh(f->id, f->shown);
    if (st == 0 || st == 3 || st == -1) { f->rc = st == 0 ? 0 : st == 3 ? 3 : 1; return 0; }   /* the turn ended, or it's stuck on us */
    return 1;
}

/* Follow a thread: live events if the server has them (it says when anything changes), else polling. */
static int follow(int id, size_t *shown)
{
    FollowCtx f = { id, 1, shown };
    int status = 0;
    char err[160];
    int r = http_events(g_host, g_port, "/api/events", g_token, 40000, on_event, &f, &status, err, sizeof err);
    if (r == 1) { printf("\n"); return f.rc; }
    if (r == -1 && status == 404) return follow_poll(id, shown);   /* an older server */
    if (r == -1) { fprintf(stderr, "c3: the live connection failed (%s); following by polling\n", err); return follow_poll(id, shown); }
    return follow_poll(id, shown);   /* the stream closed early: finish by polling */
}

static size_t current_len(int id)   /* what's already there, so a send shows only what's new */
{
    char path[64];
    snprintf(path, sizeof path, "/api/thread?id=%d", id);
    cJSON *t = api("GET", path, NULL, NULL);
    const cJSON *md = t ? cJSON_GetObjectItemCaseSensitive(t, "markdown") : NULL;
    size_t L = cJSON_IsString(md) ? strlen(md->valuestring) : 0;
    cJSON_Delete(t);
    return L;
}

static int send_and_follow(int id, const char *text)
{
    size_t shown = current_len(id);
    cJSON *b = cJSON_CreateObject();
    cJSON_AddNumberToObject(b, "id", id);
    cJSON_AddStringToObject(b, "text", text);
    cJSON *r = api("POST", "/api/send", b, NULL);
    cJSON_Delete(b);
    if (!r) return 1;
    cJSON_Delete(r);
    return follow(id, &shown);
}

/* c3 tui --demo: the terminal layer and the screen, on their own (milestone 1a; the end-to-end test drives it). */
typedef struct { char last[64]; int keys; } Demo;
static void demo_draw(Screen *s, void *ctx)
{
    Demo *d = ctx;
    int W = screen_cols(s), H = screen_rows(s);
    Style frame = { 0x7A8899, VT_DEFAULT, 0 }, title = { 0xD97757, VT_DEFAULT, VT_BOLD };
    screen_fill(s, 0, 0, W, 1, 0x2500, frame);
    screen_fill(s, 0, H - 1, W, 1, 0x2500, frame);
    screen_fill(s, 0, 0, 1, H, 0x2502, frame);
    screen_fill(s, W - 1, 0, 1, H, 0x2502, frame);
    screen_text(s, 0, 0, "\xE2\x94\x8C", frame, 1); screen_text(s, W - 1, 0, "\xE2\x94\x90", frame, 1);
    screen_text(s, 0, H - 1, "\xE2\x94\x94", frame, 1); screen_text(s, W - 1, H - 1, "\xE2\x94\x98", frame, 1);
    screen_text(s, 2, 0, " c3 \xC2\xB7 terminal check ", title, 0);
    char line[160];
    snprintf(line, sizeof line, "size: %dx%d", W, H);
    screen_text(s, 3, 2, line, STYLE_PLAIN, W - 6);
    snprintf(line, sizeof line, "last key: %s", d->keys ? d->last : "(none yet)");
    screen_text(s, 3, 3, line, STYLE_PLAIN, W - 6);
    screen_text(s, 3, 5, "wide: \xE4\xB8\xAD\xE6\x96\x87 \xF0\x9F\x99\x82 ok", STYLE_PLAIN, W - 6);
    screen_text(s, 3, H - 3, "Press q to quit.", (Style){ 0x8B949E, VT_DEFAULT, VT_ITALIC }, W - 6);
}
static int demo_key(const TermKey *k, void *ctx)
{
    Demo *d = ctx;
    if (k->key == K_CHAR && k->ch == 'q' && !k->mods) return 0;
    if (k->key == K_CHAR && k->ch == 'c' && k->mods == KM_CTRL) return 0;
    keys_name(k, d->last, sizeof d->last);
    if (k->key == K_MOUSE) snprintf(d->last, sizeof d->last, "mouse at %d,%d", k->mx, k->my);
    d->keys++;
    return 1;
}

/* c3 tui --gallery: the widgets together (milestone 1b): a conversation rendered from Markdown, a composer, the palette
 * (Ctrl+K), a status bar. The end-to-end test drives it. */
typedef struct { const Theme *th; char *md; size_t mdlen; TLines lines; int lines_w; TextView view; TextInput in; Palette pal; char note[80]; } Gallery;
static const PalItem k_gallery_cmds[] = { { "New thread", "Ctrl+N", 1 }, { "Spending", NULL, 2 }, { "Switch the model", NULL, 3 },
                                          { "Reload plugins", NULL, 4 }, { "Share as a web page", NULL, 5 } };
static void gallery_draw(Screen *s, void *ctx)
{
    Gallery *g = ctx;
    int W = screen_cols(s), H = screen_rows(s);
    Rect conv = { 0, 0, W, H - 5 }, comp = { 0, H - 5, W, 4 }, st = { 0, H - 1, W, 1 };
    box_draw(s, conv, "Conversation", g->th, 0);
    Rect ci = box_inner(conv);
    ci.x += 1; ci.w -= 2;
    if (g->lines_w != ci.w) { tlines_clear(&g->lines); md_term(g->md, g->mdlen, ci.w, g->th, &g->lines); g->lines_w = ci.w; }   /* re-flow at a new width */
    textview_draw(&g->view, s, ci, g->th);
    box_draw(s, comp, "Message", g->th, !g->pal.open);
    Rect inr = box_inner(comp);
    inr.x += 1; inr.w -= 2;
    input_draw(&g->in, s, inr, g->th, !g->pal.open, "Type a message (Markdown), Enter to send");
    status_draw(s, st, g->note[0] ? g->note : "c3 \xC2\xB7 widget gallery", "Ctrl+K commands \xC2\xB7 Enter send \xC2\xB7 Esc quit \xC2\xB7 Alt+Enter new line", g->th);
    if (g->pal.open) palette_draw(&g->pal, s, g->th);
}
static int gallery_key(const TermKey *k, void *ctx)
{
    Gallery *g = ctx;
    if (g->pal.open) {
        int r = palette_key(&g->pal, k);
        if (r >= 0) for (size_t i = 0; i < sizeof k_gallery_cmds / sizeof k_gallery_cmds[0]; i++) if (k_gallery_cmds[i].id == r) snprintf(g->note, sizeof g->note, "chose: %s", k_gallery_cmds[i].label);
        return 1;
    }
    if (k->key == K_ESC || (k->key == K_CHAR && k->ch == 'c' && k->mods == KM_CTRL)) return 0;
    if (k->key == K_CHAR && k->ch == 'k' && k->mods == KM_CTRL) { palette_open(&g->pal, k_gallery_cmds, (int)(sizeof k_gallery_cmds / sizeof k_gallery_cmds[0])); return 1; }
    Rect any = { 0, 0, 200, 100 };
    if (k->key == K_PGUP || k->key == K_PGDN || (k->key == K_MOUSE && (k->button == MBT_WHEEL_UP || k->button == MBT_WHEEL_DOWN))) { textview_key(&g->view, k, any); return 1; }
    if (input_key(&g->in, k) == 2 && g->in.len) {   /* sent: it joins the conversation */
        size_t add = g->in.len + 16;
        g->md = realloc(g->md, g->mdlen + add);
        g->mdlen += (size_t)snprintf(g->md + g->mdlen, add, "\n\n%s", g->in.buf);
        input_remember(&g->in);
        g->lines_w = 0;
        g->view.follow = 1;
    }
    return 1;
}

static void ms_draw_h(Screen *s, void *ctx) { ms_draw(ctx, s); }
static int ms_key_h(const TermKey *k, void *ctx) { return ms_key(ctx, k); }
static int ms_tick_h(void *ctx) { return ms_tick(ctx); }

int main(int argc, char **argv)
{
    if (argc < 2 || !strcmp(argv[1], "help") || !strcmp(argv[1], "--help")) {
        printf("c3: a terminal client for c3code-server\n  c3 connect <link>\n  c3 list\n  c3 new <folder> [--agent claude|codex|grok|opencode|cursor|gemini|qwen|goose|copilot] [--mode plan]\n"
               "  c3 send <id> <message...>\n  c3 chat <id>\n  c3 tui                          the full-screen terminal UI\n  c3 show <id>  |  c3 watch <id>  |  c3 stop <id>  |  c3 approve <id> yes|always|no\n");
        return argc < 2;
    }
    const char *cmd = argv[1];
    if (!strcmp(cmd, "tui") && argc > 2 && !strcmp(argv[2], "--gallery")) {
        Gallery g;
        memset(&g, 0, sizeof g);
        g.th = theme_get(getenv("C3_THEME"));
        const char *intro = "# Welcome\n\nThis is the **widget gallery**: type below and press Enter. `Ctrl+K` opens the commands.\n\n```c\nint main(void) { return 0; }\n```";
        g.mdlen = strlen(intro);
        g.md = malloc(g.mdlen + 1);
        memcpy(g.md, intro, g.mdlen + 1);
        g.view.lines = &g.lines;
        g.view.follow = 1;
        TuiHandlers h = { gallery_draw, gallery_key, NULL, &g };
        int r = tui_run(&h);
        tlines_clear(&g.lines);
        input_free(&g.in);
        input_free(&g.pal.q);
        free(g.md);
        if (r) return die("not a terminal c3 can draw in");
        return 0;
    }
    if (!strcmp(cmd, "tui") && argc > 2 && !strcmp(argv[2], "--demo")) {
        Demo d = { "", 0 };
        TuiHandlers h = { demo_draw, demo_key, NULL, &d };
        if (tui_run(&h)) return die("not a terminal c3 can draw in");
        return 0;
    }
    if (!strcmp(cmd, "connect")) {
        if (argc < 3 || !http_parse_url(argv[2], g_host, sizeof g_host, &g_port, g_token, sizeof g_token)) return die("give the link c3code-server printed (http://host:port/?t=...)");
        char p[700], dir[700];
        config_path(p, sizeof p);
        snprintf(dir, sizeof dir, "%s", p);
        for (char *s = dir + 1; *s; s++) if (*s == '/') { *s = 0; mkdir(dir, 0700); *s = '/'; }
        cJSON *t = api("GET", "/api/threads", NULL, NULL);
        if (!t) return 1;
        cJSON_Delete(t);
        FILE *f = fopen(p, "wb");
        if (!f) return die("couldn't save the link");
        cJSON *j = cJSON_CreateObject();
        cJSON_AddStringToObject(j, "link", argv[2]);
        char *s = cJSON_Print(j);
        fputs(s, f);
        fclose(f);
        chmod(p, 0600);   /* it holds the token */
        free(s);
        cJSON_Delete(j);
        printf("Connected to %s:%d.\n", g_host, g_port);
        return 0;
    }
    if (!load_server()) return die("not connected: c3 connect <link> (or set C3_SERVER)");
    if (!strcmp(cmd, "tui")) {   /* the full-screen terminal UI */
        char err[200] = "", cwd[1024];
        Engine *e = engine_http_open(g_host, g_port, g_token, err, sizeof err);
        if (!e) { fprintf(stderr, "c3: %s\n", err); return 1; }
        MainScreen *m = ms_new(e, theme_get(getenv("C3_THEME")), getcwd(cwd, sizeof cwd) ? cwd : ".");
        char kp[1200];   /* your keys: C3_KEYS, or ~/.config/c3code/keys.json */
        if (getenv("C3_KEYS")) snprintf(kp, sizeof kp, "%s", getenv("C3_KEYS"));
        else snprintf(kp, sizeof kp, "%s/.config/c3code/keys.json", getenv("HOME") ? getenv("HOME") : ".");
        char *kj = pl_read_file(kp, NULL);
        if (kj) {
            char kerr[400], note[480];
            if (!keymap_load(ms_keymap(m), kj, kerr, sizeof kerr)) { snprintf(note, sizeof note, "keys.json: %s", kerr); ms_notice(m, note); }
            free(kj);
        }
        TuiHandlers h = { ms_draw_h, ms_key_h, ms_tick_h, m };
        int r = tui_run(&h);
        ms_free(m);
        e->close(e);
        if (r) return die("not a terminal c3 can draw in");
        return 0;
    }
    if (!strcmp(cmd, "list")) {
        cJSON *a = api("GET", "/api/threads", NULL, NULL), *t;
        if (!a) return 1;
        if (!cJSON_GetArraySize(a)) printf("No threads yet: c3 new <folder>\n");
        cJSON_ArrayForEach(t, a) {
            const char *state = cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(t, "waiting")) ? "needs you" :
                                cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(t, "busy")) ? "working" : "idle";
            printf("%4d  %-9s  %-9s  %s\n", (int)cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(t, "id")),
                   cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(t, "agent")), state, cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(t, "title")));
        }
        cJSON_Delete(a);
        return 0;
    }
    if (!strcmp(cmd, "new")) {
        if (argc < 3) return die("c3 new <folder> [--agent A] [--mode plan]");
        cJSON *b = cJSON_CreateObject();
        char full[4096];
        cJSON_AddStringToObject(b, "folder", realpath(argv[2], full) ? full : argv[2]);
        for (int i = 3; i + 1 < argc; i++) {
            if (!strcmp(argv[i], "--agent")) cJSON_AddStringToObject(b, "agent", argv[++i]);
            else if (!strcmp(argv[i], "--mode")) cJSON_AddStringToObject(b, "mode", argv[++i]);
        }
        cJSON *r = api("POST", "/api/new", b, NULL);
        cJSON_Delete(b);
        if (!r) return 1;
        printf("%d\n", (int)cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(r, "id")));
        cJSON_Delete(r);
        return 0;
    }
    if (argc < 3) return die("which thread? (c3 list)");
    int id = atoi(argv[2]);
    char path[64];
    if (!strcmp(cmd, "show")) {
        snprintf(path, sizeof path, "/api/thread?id=%d", id);
        cJSON *t = api("GET", path, NULL, NULL);
        if (!t) return 1;
        const cJSON *md = cJSON_GetObjectItemCaseSensitive(t, "markdown");
        fputs(cJSON_IsString(md) ? md->valuestring : "", stdout);
        printf("\n");
        cJSON_Delete(t);
        return 0;
    }
    if (!strcmp(cmd, "watch")) { size_t shown = current_len(id); return follow(id, &shown); }
    if (!strcmp(cmd, "send")) {
        if (argc < 4) return die("c3 send <id> <message...>");
        size_t L = 0;
        for (int i = 3; i < argc; i++) L += strlen(argv[i]) + 1;
        char *text = calloc(1, L + 1);
        for (int i = 3; i < argc; i++) { if (i > 3) strcat(text, " "); strcat(text, argv[i]); }
        int rc = send_and_follow(id, text);
        free(text);
        return rc;
    }
    if (!strcmp(cmd, "chat")) {
        char line[8192];
        for (;;) {
            printf("> ");
            fflush(stdout);
            if (!fgets(line, sizeof line, stdin)) break;
            size_t n = strlen(line);
            while (n && (line[n - 1] == '\n' || line[n - 1] == '\r')) line[--n] = 0;
            if (!n) break;
            if (send_and_follow(id, line) == 1) return 1;
        }
        return 0;
    }
    if (!strcmp(cmd, "stop") || !strcmp(cmd, "approve")) {
        cJSON *b = cJSON_CreateObject();
        cJSON_AddNumberToObject(b, "id", id);
        if (!strcmp(cmd, "approve")) {
            const char *w = argc > 3 ? argv[3] : "yes";
            cJSON_AddNumberToObject(b, "choice", !strcmp(w, "always") ? 1 : !strcmp(w, "no") ? 2 : 0);
        }
        cJSON *r = api("POST", !strcmp(cmd, "stop") ? "/api/stop" : "/api/approve", b, NULL);
        cJSON_Delete(b);
        if (!r) return 1;
        cJSON_Delete(r);
        return 0;
    }
    return die("unknown command (c3 help)");
}
