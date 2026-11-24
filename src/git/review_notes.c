/* c3code: git/review_notes.c. Review comments that last: kept with the thread (saved in index.json), with a state each:
 *   open (not sent yet) -> sent (the agent has it) -> addressed (after its turn, the line changed or is gone) -> resolved
 * The review panel (ui/review_panel.c) adds, shows and sends them; this file keeps them and does the checking. */
#include "app/c3.h"

static const char *rn_state(const cJSON *c) { const char *s = jstr(c, "state"); return s ? s : "open"; }

void rn_add(Thread *t, const char *path, const char *line, const char *text)
{
    if (!t->review) t->review = cJSON_CreateArray();
    if (cJSON_GetArraySize(t->review) >= 200) cJSON_DeleteItemFromArray(t->review, 0);
    cJSON *c = cJSON_CreateObject();
    cJSON_AddStringToObject(c, "path", path ? path : "");
    cJSON_AddStringToObject(c, "line", line ? line : "");
    cJSON_AddStringToObject(c, "text", text ? text : "");
    cJSON_AddStringToObject(c, "state", "open");
    cJSON_AddItemToArray(t->review, c);
    save_index();
}

int rn_count(const Thread *t, const char *state)   /* state NULL: everything not resolved */
{
    int n = 0;
    const cJSON *c;
    cJSON_ArrayForEach(c, t->review) { const char *s = rn_state(c); n += state ? !strcmp(s, state) : strcmp(s, "resolved") != 0; }
    return n;
}

void rn_set_state(Thread *t, int i, const char *state)
{
    cJSON *c = cJSON_GetArrayItem(t->review, i);
    if (!c) return;
    cJSON_DeleteItemFromObjectCaseSensitive(c, "state");
    cJSON_AddStringToObject(c, "state", state);
    save_index();
}

void rn_delete(Thread *t, int i) { if (cJSON_GetArrayItem(t->review, i)) { cJSON_DeleteItemFromArray(t->review, i); save_index(); } }

char *rn_compose(Thread *t, int *count)   /* the open comments as one round of review; they become "sent" */
{
    size_t cap = 512, len = 0;
    char *m = malloc(cap);
    len = (size_t)snprintf(m, cap, "Review comments on your changes. Please address each one, then summarise what you changed:\n");
    int n = 0;
    cJSON *c;
    cJSON_ArrayForEach(c, t->review) {
        if (strcmp(rn_state(c), "open")) continue;
        char item[1600];
        int k = snprintf(item, sizeof item, "\n%d. %s, at the line `%s`:\n   %s\n", ++n, jstr(c, "path"), jstr(c, "line"), jstr(c, "text"));
        if (k < 0) continue;
        if ((size_t)k >= sizeof item) k = sizeof item - 1;
        if (len + (size_t)k + 1 > cap) { cap = (len + (size_t)k + 1) * 2; m = realloc(m, cap); }
        memcpy(m + len, item, (size_t)k + 1);
        len += (size_t)k;
        cJSON_DeleteItemFromObjectCaseSensitive(c, "state");
        cJSON_AddStringToObject(c, "state", "sent");
    }
    if (count) *count = n;
    if (!n) { free(m); return NULL; }
    save_index();
    return m;
}

static const char *diff_content(const char *line)   /* "+  foo();" -> "foo();" (the diff's own marks and indentation) */
{
    if (*line == '+' || *line == '-' || *line == ' ') line++;
    while (*line == ' ' || *line == '\t') line++;
    return line;
}

int rn_check_addressed(Thread *t)   /* after the agent's turn: a sent comment whose line changed or went is addressed */
{
    if (!rn_count(t, "sent")) return 0;
    wchar_t top[MAX_PATH];
    if (!git_toplevel_w(WT(t->folder), top)) return 0;
    int changed = 0;
    cJSON *c;
    cJSON_ArrayForEach(c, t->review) {
        if (strcmp(rn_state(c), "sent")) continue;
        const char *want = diff_content(jstr(c, "line") ? jstr(c, "line") : "");
        if (!*want) continue;
        wchar_t *wp = utf8_to_wide(jstr(c, "path"));
        DWORD code;
        char *now = gitf(top, &code, NULL, L"diff HEAD --no-color -- \"%ls\"", wp ? wp : L"");
        free(wp);
        BOOL still = FALSE;   /* the commented line, as it was, still in the file's diff? */
        for (char *ln = now ? strtok(now, "\n") : NULL; ln && !still; ln = strtok(NULL, "\n")) {
            size_t L = strlen(ln);
            if (L && ln[L - 1] == '\r') ln[--L] = 0;
            if (!strcmp(diff_content(ln), want) && (*ln == '+' || *ln == ' ')) still = TRUE;
        }
        free(now);
        if (!still) { cJSON_DeleteItemFromObjectCaseSensitive(c, "state"); cJSON_AddStringToObject(c, "state", "addressed"); changed++; }
    }
    if (changed) {
        char m[160];
        snprintf(m, sizeof m, "Review: %d comment%s look%s addressed (the line changed). Ctrl+K > Review comments to resolve or reopen.",
                 changed, changed == 1 ? "" : "s", changed == 1 ? "s" : "");
        log_c3(t, "info", m);
        save_index();
        ev_publish(EV_CHANGED, t->id, NULL, NULL);
    }
    return changed;
}

static void rn_on_turn_done(const Event *e, void *ctx) { (void)ctx; Thread *t = thread_by_id(e->thread); if (t) rn_check_addressed(t); }
__attribute__((constructor)) static void rn_listen(void) { ev_subscribe(EV_TURN_DONE, rn_on_turn_done, NULL); }

/* ---------- risk flags for a changed file (the rules: git/risk_rules) ---------- */

int risk_for_file(const wchar_t *top, const char *path, int deleted, int untracked, char *why, size_t cap)
{
    char *diff = NULL;
    wchar_t *wp = utf8_to_wide(path);
    if (untracked) {   /* a new file has no diff yet: its content, as added lines */
        wchar_t full[MAX_PATH];
        _snwprintf(full, MAX_PATH - 1, L"%ls\\%ls", top, wp ? wp : L"");
        full[MAX_PATH - 1] = 0;
        size_t n = 0;
        char *body = read_file(full, &n);
        if (body && n < (512u << 10)) {
            size_t cap2 = n * 2 + 16, k = 0;
            diff = malloc(cap2);
            diff[k++] = '+';
            for (size_t i = 0; i < n && k + 3 < cap2; i++) { diff[k++] = body[i]; if (body[i] == '\n' && i + 1 < n) diff[k++] = '+'; }
            diff[k] = 0;
        }
        free(body);
    } else if (!deleted) {
        DWORD code;
        diff = gitf(top, &code, NULL, L"diff HEAD --no-color -- \"%ls\"", wp ? wp : L"");
    }
    free(wp);
    int f = risk_flags(path, diff, deleted, why, cap);
    free(diff);
    return f;
}

int risk_scan_changes(const wchar_t *top, char *why, size_t cap)   /* every changed file's flags together; the reason: a secret's first */
{
    DWORD code;
    char *st = gitf(top, &code, NULL, L"--no-optional-locks status --porcelain=v1 --untracked-files=all");   /* read-only: never takes the index lock */
    int all = 0;
    if (why && cap) why[0] = 0;
    for (char *l = st && code == 0 ? strtok(st, "\n") : NULL; l; l = strtok(NULL, "\n")) {
        size_t L = strlen(l);
        if (L && l[L - 1] == '\r') l[--L] = 0;
        if (L < 4) continue;
        char c2 = l[0] == '?' ? '?' : l[1] != ' ' ? l[1] : l[0];
        const char *path = l + 3, *arrow = strstr(path, " -> ");
        if (arrow) path = arrow + 4;
        char w[160], name[512];
        snprintf(name, sizeof name, "%s", path);
        size_t n = strlen(name);
        if (n >= 2 && name[0] == '"' && name[n - 1] == '"') { memmove(name, name + 1, n - 2); name[n - 2] = 0; }
        int f = risk_for_file(top, name, c2 == 'D', c2 == '?', w, sizeof w);
        if ((f & RISK_SECRET) && why && !(all & RISK_SECRET)) snprintf(why, cap, "%s: %s", name, w);
        all |= f;
    }
    free(st);
    return all;
}
