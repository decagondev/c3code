#include "app/c3.h"

/* this file's own functions */
static void shell_done_deliver(void *x);
static void shell_worker(void *arg);
static void shell_done(ShellJob *j);

/* c3code: features/shell_command.c. Part of the single translation unit built from src/main.c (see ARCHITECTURE.md). */

/* ---------- "!command": run a shell command in the project folder ---------- */

#define WM_APP_SHELL (WM_APP + 8)


/* cmd.exe writes in the console code page, not UTF-8: convert when it isn't valid UTF-8. */
static void shell_done_deliver(void *x) { shell_done((ShellJob *)x); }   /* on the main thread (platform/pl_post_main) */

static void shell_worker(void *arg)   /* a background thread (platform/pl_thread_start) */
{
    ShellJob *j = arg;
    wchar_t *wc = utf8_to_wide(j->cmd);
    size_t n = wcslen(wc) + 32;
    wchar_t *line = malloc(n * sizeof(wchar_t));
    _snwprintf(line, n - 1, L"cmd.exe /d /s /c \"%ls\"", wc);
    line[n - 1] = 0;
    DWORD t0 = GetTickCount();
    j->code = (DWORD)-1;
    char *raw = run_capture(line, j->folder, 1 << 20, 5 * 60 * 1000, &j->code);
    j->ms = GetTickCount() - t0;
    j->output = console_to_utf8(raw);
    free(raw);
    free(line);
    free(wc);
    if (!pl_post_main(shell_done_deliver, j)) { free(j->cmd); free(j->output); free(j); }
    return;
}

void shell_run(Thread *t, const char *cmd)
{
    while (*cmd == ' ') cmd++;
    if (!*cmd) return;
    if (t->shell_running) {
        wcscpy(g_flash, L"A command is already running in this thread");
        g_flash_tick = GetTickCount();
        InvalidateRect(g_hwnd, &g_rc_status, FALSE);
        return;
    }
    ShellJob *j = calloc(1, sizeof *j);
    j->tid = t->id;
    wcsncpy(j->folder, WT(t->folder), MAX_PATH - 1);
    j->cmd = xstrdup(cmd);
    t->shell_running = TRUE;
    t->session.turn_start = GetTickCount();
    pl_thread_start(shell_worker, j);
    invalidate_chrome();
}

static void shell_done(ShellJob *j)
{
    Thread *t = thread_by_id(j->tid);
    if (t) {
        t->shell_running = FALSE;
        { char *d = j->output; for (char *q = j->output; *q; q++) if (*q != '\r') *d++ = *q; *d = 0; }   /* \r\n -> \n */
        size_t len = strlen(j->output);
        while (len && (j->output[len - 1] == '\n' || j->output[len - 1] == '\r' || j->output[len - 1] == ' ')) j->output[--len] = 0;
        cJSON *o = c3_event("shell", j->output);
        cJSON_AddStringToObject(o, "cmd", j->cmd);
        cJSON_AddNumberToObject(o, "exit", (double)j->code);
        cJSON_AddNumberToObject(o, "ms", (double)j->ms);
        if (t->view.edit && t == g_cur) g_force_bottom = TRUE;
        emit_c3(t, o);
        /* offer the output to the agent with the next message (the end of long output matters most) */
        const char *tail = j->output;
        if (len > 12000) tail = j->output + len - 12000;
        size_t cap = strlen(tail) + strlen(j->cmd) + 200;
        free(t->shell_ctx);
        t->shell_ctx = malloc(cap);
        snprintf(t->shell_ctx, cap, "I ran `%s` in the project folder (exit code %ld)%s:\n```\n%s\n```", j->cmd, (long)(int)j->code,
                 tail != j->output ? " - output truncated to the last 12000 characters" : "", tail);
        free(t->shell_ctx_cmd);
        t->shell_ctx_cmd = xstrdup(j->cmd);
        if (t == g_cur) update_attach_ui();
        invalidate_chrome();
    }
    free(j->cmd);
    free(j->output);
    free(j);
}

void shell_ctx_clear(Thread *t)
{
    free(t->shell_ctx); t->shell_ctx = NULL;
    free(t->shell_ctx_cmd); t->shell_ctx_cmd = NULL;
    if (t == g_cur) update_attach_ui();
}
