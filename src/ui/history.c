#include "app/c3.h"

/* this file's own functions */
static void hist_push(Thread *t, const char *text);
static void hist_load(Thread *t);

/* c3code: ui/history.c. Part of the single translation unit built from src/main.c (see ARCHITECTURE.md). */

/* ---------- prompt history (Up / Down in an empty composer) ---------- */

static void hist_push(Thread *t, const char *text)
{
    if (!text || !*text) return;
    if (t->nhist && !strcmp(t->hist[t->nhist - 1], text)) return;   /* no immediate duplicates */
    t->hist = realloc(t->hist, (t->nhist + 1) * sizeof(char *));
    t->hist[t->nhist++] = xstrdup(text);
}

static void hist_load(Thread *t)
{
    if (t->hist_loaded) return;
    t->hist_loaded = TRUE;
    wchar_t path[MAX_PATH];
    thread_log_path(t, path);
    char *all = read_file(path, NULL);
    for (char *p = all; p && *p; ) {
        char *nl = strchr(p, '\n');
        if (nl) *nl = 0;
        if (strstr(p, "\"c3\":\"user\"")) {
            cJSON *j = cJSON_Parse(p);
            if (j) { hist_push(t, jstr(j, "text")); cJSON_Delete(j); }
        }
        if (!nl) break;
        p = nl + 1;
    }
    free(all);
}

void hist_add(Thread *t, const char *text)
{
    if (t->hist_loaded) hist_push(t, text);
}


void composer_set(const char *utf8)   /* \n -> \r\n for the EDIT control, caret at end */
{
    size_t n = strlen(utf8), extra = 0;
    for (size_t i = 0; i < n; i++) if (utf8[i] == '\n') extra++;
    char *crlf = malloc(n + extra + 1);
    size_t k = 0;
    for (size_t i = 0; i < n; i++) { if (utf8[i] == '\n') crlf[k++] = '\r'; crlf[k++] = utf8[i]; }
    crlf[k] = 0;
    wchar_t *w = utf8_to_wide(crlf);
    g_hist_setting = TRUE;
    SetWindowTextW(g_input, w ? w : L"");
    g_hist_setting = FALSE;
    SendMessageW(g_input, EM_SETSEL, 0x7FFFFFFF, 0x7FFFFFFF);
    SendMessageW(g_input, EM_SCROLLCARET, 0, 0);
    free(w);
    free(crlf);
}

const char *hist_last(Thread *t)   /* the last message sent in it, or NULL (a declined request goes back in the box: roadmap 72a) */
{
    hist_load(t);
    return t->nhist ? t->hist[t->nhist - 1] : NULL;
}

/* Returns TRUE if the key was used for history navigation. */
BOOL hist_key(WPARAM vk)
{
    Thread *t = g_cur;
    if (!t) return FALSE;
    LRESULT line = SendMessageW(g_input, EM_LINEFROMCHAR, (WPARAM)-1, 0);
    LRESULT lines = SendMessageW(g_input, EM_GETLINECOUNT, 0, 0);
    BOOL empty = GetWindowTextLengthW(g_input) == 0;
    if (vk == VK_UP) {
        if (line != 0 || (!empty && t->hist_pos < 0)) return FALSE;   /* normal caret movement */
        hist_load(t);
        if (!t->nhist) return FALSE;
        if (t->hist_pos < 0) {
            free(t->hist_draft);
            int n = GetWindowTextLengthW(g_input);
            t->hist_draft = malloc((n + 1) * sizeof(wchar_t));
            GetWindowTextW(g_input, t->hist_draft, n + 1);
            t->hist_pos = t->nhist;
        }
        if (t->hist_pos > 0) t->hist_pos--;
        composer_set(t->hist[t->hist_pos]);
        return TRUE;
    }
    if (vk == VK_DOWN) {
        if (t->hist_pos < 0 || line != lines - 1) return FALSE;
        if (++t->hist_pos >= t->nhist) {   /* back past the newest: restore what was being typed */
            t->hist_pos = -1;
            g_hist_setting = TRUE;
            SetWindowTextW(g_input, t->hist_draft ? t->hist_draft : L"");
            g_hist_setting = FALSE;
            SendMessageW(g_input, EM_SETSEL, 0x7FFFFFFF, 0x7FFFFFFF);
        } else composer_set(t->hist[t->hist_pos]);
        return TRUE;
    }
    return FALSE;
}

/* A turn ended: send the next queued message, if any. Safe to call any time. */
void dispatch_queue(Thread *t)
{
    if (!t || !t->nqueue || t->queue_paused || t->session.busy || t->session.interrupt_tick || t->session.quiet_stop || t->session.stopping ||
        t->session.restart_pending)
        return;
    char *text = t->queue[0], *imgs = t->qimgs[0], *ctx = t->qctx[0];
    memmove(&t->queue[0], &t->queue[1], (t->nqueue - 1) * sizeof(char *));
    memmove(&t->qimgs[0], &t->qimgs[1], (t->nqueue - 1) * sizeof(char *));
    memmove(&t->qctx[0], &t->qctx[1], (t->nqueue - 1) * sizeof(char *));
    t->nqueue--;
    send_text(t, text, imgs, ctx);
    free(text);
    free(imgs);
    free(ctx);
    invalidate_chrome();
}

void clear_queue(Thread *t)
{
    for (int i = 0; i < t->nqueue; i++) { free(t->queue[i]); free(t->qimgs[i]); free(t->qctx[i]); }
    t->nqueue = 0;
    t->queue_paused = FALSE;
}



void send_prompt(void)
{
    Thread *t = g_cur;
    if (!t) return;
    int n = GetWindowTextLengthW(g_input);
    if (n == 0 && !t->nattach) {
        if (t->nqueue && t->queue_paused && !t->session.busy) {   /* Enter: send the paused queue */
            t->queue_paused = FALSE;
            dispatch_queue(t);
        }
        return;
    }
    wchar_t *w = malloc((n + 1) * sizeof(wchar_t));
    GetWindowTextW(g_input, w, n + 1);
    char *text = wide_to_utf8(w);
    free(w);
    if (!text) return;
    char *src = text, *dst = text;
    while (*src) { if (src[0] == '\r' && src[1] == '\n') src++; *dst++ = *src++; }
    *dst = 0;
    if (text[0] == '!' && text[1] && text[1] != '!') {   /* "!npm test" runs in the project folder ("!!" sends a literal "!") */
        shell_run(t, text + 1);
        hist_add(t, text);
        SetWindowTextW(g_input, L"");
        free(t->draft);
        t->draft = NULL;
        t->hist_pos = -1;
        free(text);
        return;
    }
    if (text[0] == '!' && text[1] == '!') memmove(text, text + 1, strlen(text));
    if (text[0] == '&' && text[1] && text[1] != '&' && text[1] != ' ') {   /* "&npm run dev": a background process */
        proc_start(WT(t->folder), text + 1);
        hist_add(t, text);
        SetWindowTextW(g_input, L"");
        free(t->draft);
        t->draft = NULL;
        free(text);
        return;
    }
    if (text[0] == '&' && text[1] == '&') memmove(text, text + 1, strlen(text));
    if (!_strnicmp(text, "/btw", 4) && (!text[4] || text[4] == ' ' || text[4] == '\n' || text[4] == '\t')) {   /* a question on the side (roadmap 87a), as Claude Code's own /btw */
        side_ask(t, text + 4);
        hist_add(t, text);
        SetWindowTextW(g_input, L"");
        free(t->draft);
        t->draft = NULL;
        t->hist_pos = -1;
        free(text);
        return;
    }
    if (t->provider == PROV_CLAUDE && !_strnicmp(text, "/cd", 3) && (text[3] == 0 || text[3] == ' ' || text[3] == '\t')) {   /* Claude Code moved (roadmap 97), as its own /cd: asked, never a message */
        claude_cd(t, text + 3);
        hist_add(t, text);
        SetWindowTextW(g_input, L"");
        free(t->draft);
        t->draft = NULL;
        t->hist_pos = -1;
        free(text);
        return;
    }
    {   /* Claude Code's status (roadmap 96), as its own /status: asked, never a message */
        const char *e = text + 7;
        while (*e == ' ' || *e == '\n' || *e == '\t' || *e == '\r') e++;
        if (t->provider == PROV_CLAUDE && !_strnicmp(text, "/status", 7) && !*e) {
            claude_status(t);
            hist_add(t, text);
            SetWindowTextW(g_input, L"");
            free(t->draft);
            t->draft = NULL;
            t->hist_pos = -1;
            free(text);
            return;
        }
    }
    int nimg = t->nattach;
    char *images = take_attachments(t);
    char *ctx = t->shell_ctx, *ctx_cmd = t->shell_ctx_cmd;   /* the last command's output goes with this message */
    t->shell_ctx = t->shell_ctx_cmd = NULL;
    if (ctx) update_attach_ui();

    BOOL done;
    if (!t->session.busy && t->nqueue) t->queue_paused = FALSE;   /* a new message resumes the paused queue, behind it */
    if (t->session.busy && !t->nqueue && !nimg && !ctx && (t->provider == PROV_CLAUDE || t->provider == PROV_CODEX) && t->session.agent.running && turn_steer(&t->tn, text)) {
        /* working: into the running turn (roadmap 61a): it takes it at its next step */
        log_c3(t, "user", text);
        log_c3(t, "info", "Sent while it works: it takes it at its next step.");
        hist_add(t, text);
        done = TRUE;
        invalidate_chrome();
    } else if (t->session.busy || t->nqueue) {
        /* working: queue it, send automatically when the turn ends */
        if (t->nqueue >= 8) {
            log_c3(t, "info", "The queue is full (8 messages). Wait for the current turn, or interrupt it and press Esc to discard the queue.");
            free(text);
            free(images);
            return;
        }
        t->qimgs[t->nqueue] = images;
        images = NULL;
        t->qctx[t->nqueue] = ctx ? ctx_join(ctx, ctx_cmd) : NULL;
        t->queue[t->nqueue++] = xstrdup(text);
        char line[200], msg[300];
        first_line(*text ? text : "(image)", line, sizeof line, 120);
        if (nimg) snprintf(msg, sizeof msg, "Queued: %s  \xC2\xB7  %d image%s", line, nimg, nimg == 1 ? "" : "s");
        else snprintf(msg, sizeof msg, "Queued: %s", line);
        log_c3(t, "info", msg);
        hist_add(t, text);
        done = TRUE;
        invalidate_chrome();
        dispatch_queue(t);   /* idle with a resumed queue: start now */
    } else if (g_undo_send && !t->ps_text) {   /* a moment to take it back: "Sending... Undo" */
        t->ps_text = xstrdup(text);
        t->ps_images = images ? xstrdup(images) : NULL;
        t->ps_ctx = ctx ? ctx_join(ctx, ctx_cmd) : NULL;
        t->ps_tick = GetTickCount();
        SetTimer(g_hwnd, TIMER_SEND, 250, NULL);
        update_attach_ui();
        done = TRUE;
    } else {
        char *joined = ctx ? ctx_join(ctx, ctx_cmd) : NULL;
        done = send_text(t, text, images, joined);
        free(joined);
    }
    free(ctx);
    free(ctx_cmd);
    free(images);
    if (done) {
        SetWindowTextW(g_input, L"");
        free(t->draft);
        t->draft = NULL;
        t->hist_pos = -1;
    }
    free(text);
}

static void steer_failed(void *thread, const char *text, const char *why)   /* Codex didn't take a message while it worked (its turn had ended): it goes as the next one (roadmap 61a) */
{
    Thread *t = thread;
    (void)why;
    if (!t || !text || !*text || t->nqueue >= 8) return;
    t->qimgs[t->nqueue] = NULL;
    t->qctx[t->nqueue] = NULL;
    t->queue[t->nqueue++] = xstrdup(text);
    log_c3(t, "info", "That turn had just ended, so it goes as your next message.");
    invalidate_chrome();
    dispatch_queue(t);
}
__attribute__((constructor)) static void steer_register(void) { g_steer_failed = steer_failed; }
