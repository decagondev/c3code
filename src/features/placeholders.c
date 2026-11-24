#include "app/c3.h"

/* this file's own functions */
static char *last_error_text(Thread *t);
static char *thread_placeholder(const char *name, void *ctx);

/* c3code: features/placeholders.c. Part of the single translation unit built from src/main.c (see ARCHITECTURE.md). */

/* ---------- saved prompts: {{placeholders}} filled in when inserted ---------- */

static char *last_error_text(Thread *t)
{
    int n = 0;
    char *storage = NULL, **v = log_lines(t, &n, &storage), *out = NULL;
    for (int i = n - 1; i >= 0 && !out; i--) {
        if (!strstr(v[i], "\"error\"") && !strstr(v[i], "\"exit\"")) continue;
        cJSON *j = cJSON_Parse(v[i]);
        if (j) { char *m = fix_message(j); if (m) { free(m); out = xstrdup(jstr(j, "text") ? jstr(j, "text") : ""); } cJSON_Delete(j); }
    }
    free(v);
    free(storage);
    return out;
}

static char *thread_placeholder(const char *name, void *ctx)   /* a placeholder's value for this thread, or NULL */
{
    Thread *t = ctx;
    char *val = NULL;
    if (!strcmp(name, "branch")) val = xstrdup(t->git_branch[0] ? t->git_branch : "(no git branch)");
    else if (!strcmp(name, "folder")) val = xstrdup(t->folder);
    else if (!strcmp(name, "date")) { time_t now = time(NULL); char d[40]; strftime(d, sizeof d, "%Y-%m-%d", localtime(&now)); val = xstrdup(d); }
    else if (!strcmp(name, "changes")) {
        wchar_t top[MAX_PATH];
        DWORD code;
        val = git_toplevel_w(WT(t->folder), top) ? gitf(top, &code, NULL, L"diff HEAD --stat") : NULL;
        if (!val || !*val) { free(val); val = xstrdup("(no uncommitted changes)"); }
        size_t L = strlen(val);
        while (L && (val[L - 1] == '\n' || val[L - 1] == '\r')) val[--L] = 0;
    } else if (!strcmp(name, "clipboard")) {
        val = pl_clipboard_text();   /* platform */
        if (!val) val = xstrdup("");
    } else if (!strcmp(name, "last_error")) {
        val = last_error_text(t);
        if (!val) val = xstrdup("(no recent error in this thread)");
    }
    return val;
}

char *expand_placeholders(Thread *t, const char *body) { return ph_expand(body, thread_placeholder, t); }   /* core/placeholders */
