#include "app/c3.h"

/* this file's own functions */
static void cmdjob_result_deliver(void *x);
static void cmdjob_worker(void *arg);
static void webhook_worker(void *arg);

/* c3code: work/project_settings.c. Part of the single translation unit built from src/main.c (see ARCHITECTURE.md). */

/* ---------- per-project settings: worktree setup and hooks ---------- */

const char *projset_get(const Thread *t, const char *name)
{
    if (!g_projset) return NULL;
    char key[MAX_PATH * 3];
    allow_key(t, key, sizeof key);
    const char *v = jstr(cJSON_GetObjectItemCaseSensitive(g_projset, key), name);
    return v && *v ? v : NULL;
}

void projset_set(const Thread *t, const char *name, const char *value)   /* NULL or "": remove it */
{
    if (!g_projset) g_projset = cJSON_CreateObject();
    char key[MAX_PATH * 3];
    allow_key(t, key, sizeof key);
    cJSON *o = cJSON_GetObjectItemCaseSensitive(g_projset, key);
    if (!cJSON_IsObject(o)) { cJSON_DeleteItemFromObjectCaseSensitive(g_projset, key); o = cJSON_AddObjectToObject(g_projset, key); }
    cJSON_DeleteItemFromObjectCaseSensitive(o, name);
    if (value && *value) cJSON_AddStringToObject(o, name, value);
    save_index();
}

/* Project settings: what a new worktree needs, and commands that run at set moments. */
/* Run a list of commands (one per line) in a folder; stops at the first failure. */

#define WM_APP_CMDJOB (WM_APP + 21)


static void cmdjob_result_deliver(void *x) { cmdjob_result((CmdJob *)x); }   /* on the main thread (platform/pl_post_main) */

static void cmdjob_worker(void *arg)   /* a background thread (platform/pl_thread_start) */
{
    CmdJob *j = arg;
    DWORD t0 = GetTickCount();
    j->code = 0;
    if (j->copy) {   /* files the worktree needs but git doesn't carry (.env ...) */
        for (char *q = strtok(j->copy, "\n"); q; q = strtok(NULL, "\n")) {
            while (*q == ' ') q++;
            if (!*q) continue;
            wchar_t rel[MAX_PATH], src[MAX_PATH], dst[MAX_PATH];
            utf8_to_wbuf(q, rel, MAX_PATH);
            for (wchar_t *c = rel; *c; c++) if (*c == L'/') *c = L'\\';
            _snwprintf(src, MAX_PATH - 1, L"%ls\\%ls", j->from, rel);
            _snwprintf(dst, MAX_PATH - 1, L"%ls\\%ls", j->folder, rel);
            src[MAX_PATH - 1] = dst[MAX_PATH - 1] = 0;
            wchar_t dir[MAX_PATH];
            wcscpy(dir, dst);
            wchar_t *sl = wcsrchr(dir, L'\\');
            if (sl) { *sl = 0; SHCreateDirectoryExW(NULL, dir, NULL); }
            CopyFileW(src, dst, FALSE);
        }
    }
    char *b = NULL;
    size_t l = 0, c = 0;
    for (char *q = j->cmds; q && *q; ) {
        char *nl = strchr(q, '\n');
        if (nl) *nl = 0;
        while (*q == ' ') q++;
        if (*q) {
            wchar_t *wc = utf8_to_wide(q), line[1200];
            _snwprintf(line, 1199, L"cmd.exe /d /s /c \"%ls\"", wc ? wc : L"");
            line[1199] = 0;
            free(wc);
            DWORD code = 1;
            char *raw = run_capture(line, j->folder, 1 << 20, 30 * 60 * 1000, &code);
            char *u = console_to_utf8(raw ? raw : "");
            free(raw);
            buf_add(&b, &l, &c, "$ ", 2);
            buf_add(&b, &l, &c, q, strlen(q));
            buf_add(&b, &l, &c, "\n", 1);
            buf_add(&b, &l, &c, u, strlen(u));
            free(u);
            if (code != 0) { j->code = (int)code; snprintf(j->failed, sizeof j->failed, "%s", q); break; }
        }
        if (!nl) break;
        q = nl + 1;
    }
    j->out = b;
    j->ms = GetTickCount() - t0;
    if (!pl_post_main(cmdjob_result_deliver, j)) { free(j->cmds); free(j->copy); free(j->out); free(j); }
    return;
}

void cmdjob_start(Thread *t, int kind, const char *cmds, const char *copy, const wchar_t *from)
{
    CmdJob *j = calloc(1, sizeof *j);
    j->tid = t->id;
    j->kind = kind;
    wcsncpy(j->folder, WT(t->folder), MAX_PATH - 1);
    if (from) wcsncpy(j->from, from, MAX_PATH - 1);
    j->cmds = cmds ? xstrdup(cmds) : NULL;
    j->copy = copy ? xstrdup(copy) : NULL;
    pl_thread_start(cmdjob_worker, j);
}

char *tail_lines(const char *s, int n) { return tu_tail_lines(s, n); }   /* core/textutil */

void cmdjob_result(CmdJob *j)
{
    Thread *t = thread_by_id(j->tid);
    if (t && j->kind == CJ_SETUP) {
        t->setup_running = FALSE;
        if (j->code == 0) {
            char line[200];
            snprintf(line, sizeof line, "Worktree ready (setup took %.1fs).", j->ms / 1000.0);
            log_c3(t, "info", line);
            if (t->setup_msg) {   /* what was waiting goes now */
                char *m = t->setup_msg, *im = t->setup_images, *cx = t->setup_ctx;
                t->setup_msg = t->setup_images = t->setup_ctx = NULL;
                send_text(t, m, im, cx);
                free(m); free(im); free(cx);
            }
        } else {
            t->setup_failed = TRUE;
            char *tl = tail_lines(j->out ? j->out : "", 40);
            cJSON *o = c3_event("shell", tl);
            cJSON_AddStringToObject(o, "cmd", j->failed);
            cJSON_AddNumberToObject(o, "exit", j->code);
            cJSON_AddNumberToObject(o, "ms", j->ms);
            emit_c3(t, o);
            free(tl);
            log_c3(t, "error", "Worktree setup failed, so nothing was sent to the agent. Fix it (right-click the output > Ask the agent to fix this, "
                               "or change Project settings) and send again.");
            if (t->setup_msg) {   /* back to you, not to an agent in a broken worktree */
                if (t == g_cur) composer_set(t->setup_msg);
                free(t->setup_msg); free(t->setup_images); free(t->setup_ctx);
                t->setup_msg = t->setup_images = t->setup_ctx = NULL;
            }
            if (t->loop_id) { Loop *L = loop_by_id(t->loop_id); if (L) loop_finish(L, LS_PAUSED, "the worktree setup failed"); }
        }
        invalidate_chrome();
    } else if (t && j->kind == CJ_AFTER_TURN) {
        if (j->code == 0) {
            if (projset_get(t, "verbose")) {
                cJSON *o = c3_event("shell", j->out ? j->out : "");
                cJSON_AddStringToObject(o, "cmd", "after-turn hook");
                cJSON_AddNumberToObject(o, "exit", 0);
                cJSON_AddNumberToObject(o, "ms", j->ms);
                emit_c3(t, o);
            } else log_c3(t, "info", "\xE2\x9C\x93 After-turn checks passed.");
        } else {
            char *tl = tail_lines(j->out ? j->out : "", 60);
            cJSON *o = c3_event("shell", tl);
            cJSON_AddStringToObject(o, "cmd", j->failed);
            cJSON_AddNumberToObject(o, "exit", j->code);
            cJSON_AddNumberToObject(o, "ms", j->ms);
            emit_c3(t, o);
            free(tl);
            set_notice(t, L"a check failed");
        }
    }
    free(j->cmds);
    free(j->copy);
    free(j->out);
    free(j);
}

/* Webhook (Slack-style): {"text": "..."} posted with curl (built into Windows 10+), off the UI thread. */
static void webhook_worker(void *arg)   /* a background thread */
{
    char *payload = arg, *url = payload + strlen(payload) + 1;
    wchar_t tmp[MAX_PATH], tdir[MAX_PATH];
    GetTempPathW(MAX_PATH, tdir);
    _snwprintf(tmp, MAX_PATH - 1, L"%lsc3hook-%lu.json", tdir, GetTickCount());
    tmp[MAX_PATH - 1] = 0;
    FILE *f = _wfopen(tmp, L"wb");
    if (f) { fputs(payload, f); fclose(f); }
    wchar_t *wu = utf8_to_wide(url), cmd[2200];
    _snwprintf(cmd, 2199, L"curl.exe -s -m 20 -X POST -H \"Content-Type: application/json\" --data-binary \"@%ls\" \"%ls\"", tmp, wu ? wu : L"");
    cmd[2199] = 0;
    free(wu);
    DWORD code;
    free(run_capture(cmd, NULL, 1 << 14, 30000, &code));
    DeleteFileW(tmp);
    free(payload);
    return;
}

void hooks_turn_end(Thread *t)
{
    const char *after = projset_get(t, "after_turn");
    if (after && !t->loop_id && t->offer != 1) cmdjob_start(t, CJ_AFTER_TURN, after, NULL, NULL);   /* loops have their own check */
    const char *hook = projset_get(t, "webhook");
    if (hook && !strncmp(hook, "http", 4)) {
        char *title = xstrdup(t->title), msg[600];
        snprintf(msg, sizeof msg, "c3code: \xE2\x80\x9C%s\xE2\x80\x9D (%s) %s.", title ? title : "", k_prov_names_a[t->provider], t->offer == 1 ? "stopped with an error" : "finished a turn");
        free(title);
        cJSON *o = cJSON_CreateObject();
        cJSON_AddStringToObject(o, "text", msg);
        char *js = cJSON_PrintUnformatted(o);
        cJSON_Delete(o);
        size_t a = strlen(js), b2 = strlen(hook);
        char *buf = malloc(a + b2 + 2);
        memcpy(buf, js, a + 1);
        memcpy(buf + a + 1, hook, b2 + 1);
        cJSON_free(js);
        pl_thread_start(webhook_worker, buf);
    }
}

/* ---- its commands in the palette (ui/commands.h) ---- */


/* ---- its menu items (ui/menus.h) ---- */

