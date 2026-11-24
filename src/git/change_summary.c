#include "app/c3.h"

/* this file's own functions */
static void snap_free(Snap *s);
static void snap_add(Snap *s, const char *path, int add, int del);
static void snap_result_deliver(void *x);
static void snap_worker(void *arg);
static void snap_start(Thread *t, BOOL after);
static int snap_find(const Snap *s, const char *path);

/* c3code: git/change_summary.c. Part of the single translation unit built from src/main.c (see ARCHITECTURE.md). */

/* ---------- per-turn change summary: git numstat before and after a turn ---------- */

#define WM_APP_SNAP (WM_APP + 12)


static void snap_free(Snap *s)
{
    if (!s) return;
    for (int i = 0; i < s->n; i++) free(s->path[i]);
    free(s->path);
    free(s->add);
    free(s->del);
    free(s->tadd);
    free(s->tdel);
    free(s->hash);
    free(s);
}

static void snap_add(Snap *s, const char *path, int add, int del)
{
    if (s->n % 64 == 0) {
        s->path = realloc(s->path, (size_t)(s->n + 64) * sizeof *s->path);
        s->add = realloc(s->add, (size_t)(s->n + 64) * sizeof *s->add);
        s->del = realloc(s->del, (size_t)(s->n + 64) * sizeof *s->del);
        s->tadd = realloc(s->tadd, (size_t)(s->n + 64) * sizeof *s->tadd);
        s->tdel = realloc(s->tdel, (size_t)(s->n + 64) * sizeof *s->tdel);
        s->hash = realloc(s->hash, (size_t)(s->n + 64) * sizeof *s->hash);
    }
    s->path[s->n] = xstrdup(path);
    s->add[s->n] = add;
    s->del[s->n] = del;
    s->tadd[s->n] = s->tdel[s->n] = -1, s->hash[s->n] = 0, s->n++;
}

int count_lines_file(const wchar_t *folder, const char *rel)
{
    wchar_t w[MAX_PATH], full[MAX_PATH];
    utf8_to_wbuf(rel, w, MAX_PATH);
    _snwprintf(full, MAX_PATH - 1, L"%ls\\%ls", folder, w);
    full[MAX_PATH - 1] = 0;
    size_t n = 0;
    char *d = read_file(full, &n);
    if (!d) return 0;
    int lines = 0;
    for (size_t i = 0; i < n && i < (2u << 20); i++) if (d[i] == '\n') lines++;
    if (n && d[n - 1] != '\n') lines++;
    free(d);
    return lines;
}

/* numstat against `base` (a commit, or "" for the index) plus untracked files. */

static void snap_result_deliver(void *x) { snap_result((Snap *)x); }   /* on the main thread (platform/pl_post_main) */

static void snap_worker(void *arg)   /* a background thread (platform/pl_thread_start) */
{
    Snap *s = arg;
    wchar_t git[MAX_PATH], cmd[MAX_PATH * 2 + 160];
    if (find_git(git)) {
        DWORD code = 1;
        if (!s->after) ckpt_create(s->folder, s->ckpt);   /* the whole working tree, for "Undo this turn" */
        if (!s->after) {   /* remember where we started */
            _snwprintf(cmd, MAX_PATH * 2 + 159, L"\"%ls\" rev-parse HEAD", git);
            char *h = run_capture(cmd, s->folder, 4096, 5000, &code);
            if (h && code == 0) { snprintf(s->head, sizeof s->head, "%.40s", h); }
            free(h);
        }
        wchar_t base[64] = L"";
        if (s->head[0]) MultiByteToWideChar(CP_UTF8, 0, s->head, -1, base, 64);
        _snwprintf(cmd, MAX_PATH * 2 + 159, L"\"%ls\" -c core.quotepath=off diff %ls --numstat", git, base);
        char *out = run_capture(cmd, s->folder, 8u << 20, 20000, &code);
        if (out && code == 0) {
            s->ok = TRUE;
            for (char *p = out; *p; ) {
                char *nl = strchr(p, '\n');
                if (nl) *nl = 0;
                char *t1 = strchr(p, '\t'), *t2 = t1 ? strchr(t1 + 1, '\t') : NULL;
                if (t1 && t2) {
                    size_t L = strlen(t2 + 1);
                    if (L && t2[L] == '\r') t2[L] = 0;
                    snap_add(s, t2 + 1, p[0] == '-' ? 0 : atoi(p), t1[1] == '-' ? 0 : atoi(t1 + 1));
                }
                if (!nl) break;
                p = nl + 1;
            }
        }
        free(out);
        _snwprintf(cmd, MAX_PATH * 2 + 159, L"\"%ls\" -c core.quotepath=off ls-files --others --exclude-standard", git);
        out = run_capture(cmd, s->folder, 8u << 20, 20000, &code);
        if (out && code == 0) {
            for (char *p = out; *p; ) {
                char *nl = strchr(p, '\n');
                if (nl) *nl = 0;
                size_t L = strlen(p);
                if (L && p[L - 1] == '\r') p[--L] = 0;
                if (L) snap_add(s, p, count_lines_file(s->folder, p), 0);
                if (!nl) break;
                p = nl + 1;
            }
        }
        free(out);
        for (int i = 0; i < s->n; i++) {   /* each changed file's fingerprint: the same counts can hide a new edit */
            wchar_t *wp = utf8_to_wide(s->path[i]), full[MAX_PATH];
            _snwprintf(full, MAX_PATH - 1, L"%ls\\%ls", s->folder, wp ? wp : L"");
            full[MAX_PATH - 1] = 0;
            free(wp);
            size_t n = 0;
            char *body = read_file(full, &n);
            unsigned long long h = 1469598103934665603ULL;   /* FNV-1a */
            for (size_t k = 0; body && k < n; k++) { h ^= (unsigned char)body[k]; h *= 1099511628211ULL; }
            s->hash[i] = body ? h : 1;
            free(body);
        }
        if (s->after && s->since[0]) {   /* what changed during the turn itself: against the turn's checkpoint */
            wchar_t since[64];
            MultiByteToWideChar(CP_UTF8, 0, s->since, -1, since, 64);
            _snwprintf(cmd, MAX_PATH * 2 + 159, L"\"%ls\" -c core.quotepath=off diff %ls --numstat", git, since);
            out = run_capture(cmd, s->folder, 8u << 20, 20000, &code);
            for (char *p = out && code == 0 ? out : NULL; p && *p; ) {
                char *nl = strchr(p, '\n');
                if (nl) *nl = 0;
                char *t1 = strchr(p, '\t'), *t2 = t1 ? strchr(t1 + 1, '\t') : NULL;
                if (t1 && t2) {
                    size_t L = strlen(t2 + 1);
                    if (L && t2[L] == '\r') t2[L] = 0;
                    int k = snap_find(s, t2 + 1);
                    if (k >= 0) { s->tadd[k] = p[0] == '-' ? 0 : atoi(p); s->tdel[k] = t1[1] == '-' ? 0 : atoi(t1 + 1); }
                }
                if (!nl) break;
                p = nl + 1;
            }
            free(out);
        }
    }
    if (!pl_post_main(snap_result_deliver, s)) snap_free(s);
    return;
}

static void snap_start(Thread *t, BOOL after)
{
    Snap *s = calloc(1, sizeof *s);
    s->tid = t->id;
    s->after = after;
    wcsncpy(s->folder, WT(t->folder), MAX_PATH - 1);
    if (after && t->snap_before) { strcpy(s->head, t->snap_before->head); strcpy(s->since, t->snap_before->ckpt); }   /* the same commit; the turn's checkpoint */
    pl_thread_start(snap_worker, s);
}

void snap_begin(Thread *t)
{
    if (!t->git_repo || t->session.busy) return;   /* a queued message continues the same measured turn */
    snap_free(t->snap_before);
    t->snap_before = NULL;
    t->snap_pending = TRUE;
    snap_start(t, FALSE);
}

void snap_end(Thread *t)
{
    if (t->snap_before) snap_start(t, TRUE);
}

static int snap_find(const Snap *s, const char *path)
{
    for (int i = 0; i < s->n; i++) if (!strcmp(s->path[i], path)) return i;
    return -1;
}

void snap_result(Snap *s)
{
    Thread *t = thread_by_id(s->tid);
    if (!t || !s->ok) { snap_free(s); return; }
    if (!s->after) {   /* the "before" picture: keep it until the turn ends */
        t->snap_pending = FALSE;
        if (s->ckpt[0]) {   /* recorded in the thread (not shown): what "Undo this turn" restores */
            cJSON *ck = c3_event("checkpoint", "");
            cJSON_AddStringToObject(ck, "commit", s->ckpt);
            emit_c3(t, ck);
        }
        snap_free(t->snap_before);
        t->snap_before = s;
        if (!t->session.busy) snap_end(t);   /* a very short turn already finished */
        return;
    }
    Snap *b = t->snap_before;
    if (!b) { snap_free(s); return; }
    int files = 0, adds = 0, dels = 0;
    cJSON *list = cJSON_CreateArray();
    for (int i = 0; i < s->n; i++) {   /* files whose diff against the starting commit changed during the turn */
        int k = snap_find(b, s->path[i]);
        int da = k < 0 ? s->add[i] : s->add[i] - b->add[k], dd = k < 0 ? s->del[i] : s->del[i] - b->del[k];
        if (k >= 0 && !da && !dd) {
            if (s->hash[i] == b->hash[k]) continue;   /* really unchanged */
            if (s->tadd[i] >= 0) { da = s->tadd[i]; dd = s->tdel[i]; }   /* edited again (same counts): the turn's own lines */
        }
        files++;
        adds += da > 0 ? da : 0;
        dels += dd > 0 ? dd : 0;
        if (cJSON_GetArraySize(list) < 50) {
            cJSON *f = cJSON_CreateObject();
            cJSON_AddStringToObject(f, "path", s->path[i]);
            cJSON_AddNumberToObject(f, "add", da);
            cJSON_AddNumberToObject(f, "del", dd);
            cJSON_AddItemToArray(list, f);
        }
    }
    for (int k = 0; k < b->n; k++)   /* changes that were undone during the turn */
        if (snap_find(s, b->path[k]) < 0) { files++; dels += 0; }
    char ckpt[48];
    snprintf(ckpt, sizeof ckpt, "%s", b->ckpt);
    snap_free(t->snap_before);
    t->snap_before = NULL;
    snap_free(s);
    if (!files) { cJSON_Delete(list); return; }
    char line[120];
    snprintf(line, sizeof line, "%d file%s changed, +%d \xE2\x88\x92%d", files, files == 1 ? "" : "s", adds, dels);
    cJSON *o = c3_event("changes", line);
    cJSON_AddItemToObject(o, "files", list);
    if (ckpt[0]) cJSON_AddStringToObject(o, "ckpt", ckpt);
    emit_c3(t, o);
    tests_after_changes(t);   /* proof of testing, if the project has a test command (work/project_tests.c) */
}
