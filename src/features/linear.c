/* c3code: features/linear.c. Linear: connect with a personal API key (sealed by Windows), start a thread from an issue or
 * import issues to the board, and keep the issue up to date: In Progress when work starts, the pull request attached and
 * In Review after a push, Done with a summary when the card is done. The API: work/linear_api. */
#include "app/c3.h"

static BOOL linear_conn(LinearConn *c)   /* the stored key, unsealed (main thread) */
{
    memset(c, 0, sizeof *c);
    if (!g_linear_key[0]) return FALSE;
    char *k = pl_unprotect(g_linear_key);
    if (!k) return FALSE;
    snprintf(c->key, sizeof c->key, "%s", k);
    SecureZeroMemory(k, strlen(k));
    free(k);
    snprintf(c->url, sizeof c->url, "%s", g_linear_url);
    return TRUE;
}

/* ---- jobs in the background ---- */

typedef enum { LJ_CONNECT, LJ_START, LJ_IMPORT, LJ_MOVE, LJ_PR, LJ_DONE, LJ_GH2LIN, LJ_LIN2GH, LJ_SPEC2LIN, LJ_SUBSPEC } LjKind;
typedef struct { LjKind kind; LinearConn c; int tid; char ident[24], team[24], folder[MAX_PATH * 3], arg[1600]; char err[200], result[400]; cJSON *data, *links; BOOL ok; } LinJob;
static const char *link_of(const char *key) { const cJSON *v = g_issue_links ? cJSON_GetObjectItemCaseSensitive(g_issue_links, key) : NULL; return cJSON_IsString(v) ? v->valuestring : NULL; }
static void link_set(const char *key, const char *val) { if (!g_issue_links) g_issue_links = cJSON_CreateObject(); cJSON_DeleteItemFromObjectCaseSensitive(g_issue_links, key); cJSON_AddStringToObject(g_issue_links, key, val); }

static void lj_deliver(void *x);
static void lj_worker(void *x)
{
    LinJob *j = x;
    switch (j->kind) {
    case LJ_CONNECT: j->ok = linear_viewer(&j->c, j->result, sizeof j->result, j->err, sizeof j->err); break;
    case LJ_START: case LJ_SUBSPEC: j->data = linear_issue(&j->c, j->ident, j->err, sizeof j->err); j->ok = j->data != NULL; break;
    case LJ_IMPORT: j->data = linear_issues(&j->c, j->team, j->err, sizeof j->err); j->ok = j->data != NULL; break;
    case LJ_MOVE: j->ok = linear_move(&j->c, j->ident, "In Progress", "started", j->err, sizeof j->err); break;
    case LJ_PR: {   /* the branch's pull request, if there is one: attached, and the issue goes to review */
        int code;
        char *o = pl_run("gh pr view --json url,number", j->folder, NULL, 1u << 16, 30000, &code);
        cJSON *pr = code == 0 && o ? cJSON_Parse(o) : NULL;
        free(o);
        const char *url = jstr(pr, "url");
        if (url) {
            char title[60];
            snprintf(title, sizeof title, "Pull request #%d", (int)cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(pr, "number")));
            j->ok = linear_attach(&j->c, j->ident, url, title, j->err, sizeof j->err) && linear_move(&j->c, j->ident, "In Review", "started", j->err, sizeof j->err);
            snprintf(j->result, sizeof j->result, "%s", url);
        }
        cJSON_Delete(pr);
        break;
    }
    case LJ_DONE:
        j->ok = linear_move(&j->c, j->ident, "Done", "completed", j->err, sizeof j->err);
        if (j->ok && j->arg[0]) linear_comment(&j->c, j->ident, j->arg, j->err, sizeof j->err);
        break;
    case LJ_GH2LIN: {   /* the repository's open GitHub issues, each once, into the team */
        int code;
        char *o = pl_run("gh issue list --state open --limit 50 --json number,title,body,url", j->folder, NULL, 4u << 20, 60000, &code);
        cJSON *arr = code == 0 && o ? cJSON_Parse(o) : NULL, *it;
        free(o);
        j->data = cJSON_CreateObject();   /* the new links */
        if (!cJSON_IsArray(arr)) snprintf(j->err, sizeof j->err, "couldn't list GitHub issues (gh, signed in, in a GitHub repository)");
        cJSON_ArrayForEach(it, arr) {
            const char *url = jstr(it, "url");
            char key[400];
            snprintf(key, sizeof key, "gh:%s", url ? url : "");
            if (!url || cJSON_GetObjectItemCaseSensitive(j->links, key)) continue;   /* copied before */
            size_t cap = strlen(jstr(it, "body") ? jstr(it, "body") : "") + strlen(url) + 64;
            char *d = malloc(cap);
            snprintf(d, cap, "%s\n\nFrom GitHub: %s", jstr(it, "body") ? jstr(it, "body") : "", url);
            char *id = linear_create(&j->c, j->team, jstr(it, "title"), d, j->err, sizeof j->err);
            free(d);
            if (id) { cJSON_AddStringToObject(j->data, key, id); free(id); }
        }
        cJSON_Delete(arr);
        j->ok = cJSON_GetArraySize(j->data) > 0 || !j->err[0];
        break;
    }
    case LJ_LIN2GH: {   /* one Linear issue as a GitHub issue; its link back on the Linear issue */
        cJSON *is = linear_issue(&j->c, j->ident, j->err, sizeof j->err);
        if (!is) break;
        char bodyf[MAX_PATH * 3], title[400], cmd[700];
        snprintf(bodyf, sizeof bodyf, "%s\\c3code-linear-body.txt", j->arg);
        size_t cap = strlen(jstr(is, "description") ? jstr(is, "description") : "") + 300;
        char *b = malloc(cap);
        snprintf(b, cap, "%s\n\nFrom Linear: %s", jstr(is, "description") ? jstr(is, "description") : "", jstr(is, "url") ? jstr(is, "url") : j->ident);
        pl_write_file(bodyf, b, strlen(b));
        free(b);
        size_t k = 0;   /* the title, quoted for the command line */
        for (const char *p = jstr(is, "title") ? jstr(is, "title") : j->ident; *p && k + 3 < sizeof title; p++) { if (*p == '"') title[k++] = '\\'; title[k++] = *p; }
        title[k] = 0;
        snprintf(cmd, sizeof cmd, "gh issue create --title \"%s: %s\" --body-file \"%s\"", j->ident, title, bodyf);
        int code;
        char *o = pl_run(cmd, j->folder, NULL, 1u << 16, 60000, &code);
        pl_delete_file(bodyf);
        char *url = o ? strstr(o, "https://") : NULL;
        if (code == 0 && url) {
            char *e = strpbrk(url, "\r\n ");
            if (e) *e = 0;
            snprintf(j->result, sizeof j->result, "%s", url);
            linear_attach(&j->c, j->ident, url, "GitHub issue", j->err, sizeof j->err);
            j->ok = TRUE;
        } else snprintf(j->err, sizeof j->err, "gh couldn't create the issue: %.150s", o ? o : "");
        free(o);
        cJSON_Delete(is);
        break;
    }
    case LJ_SPEC2LIN: {   /* the spec's unticked items, each once */
        char (*items)[400] = malloc(sizeof(char[400]) * 60);
        int n = spec_open_items(j->arg, items, 60);
        j->data = cJSON_CreateObject();
        for (int i = 0; i < n; i++) {
            char key[700];
            snprintf(key, sizeof key, "spec:%s|%s", j->folder, items[i]);
            if (cJSON_GetObjectItemCaseSensitive(j->links, key)) continue;
            char d[700];
            snprintf(d, sizeof d, "From the project spec (SPEC.md) in %s.", j->folder);
            char *id = linear_create(&j->c, j->team, items[i], d, j->err, sizeof j->err);
            if (id) { cJSON_AddStringToObject(j->data, key, id); free(id); }
        }
        free(items);
        j->ok = !j->err[0];
        break;
    }
    }
    SecureZeroMemory(j->c.key, sizeof j->c.key);
    if (!pl_post_main(lj_deliver, j)) { cJSON_Delete(j->data); free(j); }
}
static void lj_go(LinJob *j) { pl_thread_start(lj_worker, j); }
static LinJob *lj_new(LjKind k, Thread *t)
{
    LinJob *j = calloc(1, sizeof *j);
    j->kind = k;
    if (!linear_conn(&j->c)) { free(j); wcscpy(g_flash, L"Connect Linear first: Ctrl+K > Connect Linear"); g_flash_tick = GetTickCount(); InvalidateRect(g_hwnd, &g_rc_status, FALSE); return NULL; }
    if (t) { j->tid = t->id; snprintf(j->ident, sizeof j->ident, "%s", t->linear_id); u8_set(j->folder, sizeof j->folder, t->folder); }
    return j;
}

static void start_thread_from(cJSON *is, Thread *base)   /* an issue becomes a thread (its own worktree, in git) */
{
    if (!base) return;
    const wchar_t *folder = base->wt_main[0] ? WT(base->wt_main) : WT(base->folder);
    wchar_t top[MAX_PATH], name[80];
    _snwprintf(name, 79, L"%hs", jstr(is, "identifier") ? jstr(is, "identifier") : "linear");
    Thread *t = git_toplevel_w(folder, top) ? worktree_thread(folder, base->provider, name, TRUE) : NULL;
    if (!t) { t = thread_new(folder, base->mode, base->provider); if (t) { folder_defaults_apply(t); tab_open(t); thread_select(t); } }
    if (!t) return;
    snprintf(t->linear_id, sizeof t->linear_id, "%s", jstr(is, "identifier") ? jstr(is, "identifier") : "");
    char *task = linear_task_text(is);
    char blockers[8][24];
    int nb = linear_blockers(is, blockers, 8);
    Thread *wait_for = NULL;
    for (int i = 0; i < nb && !wait_for; i++)   /* a blocker being worked on here: this waits for it */
        for (int k = 0; k < g_nthreads; k++) if (g_threads[k] != t && !strcmp(g_threads[k]->linear_id, blockers[i]) && !g_threads[k]->archived) { wait_for = g_threads[k]; break; }
    if (wait_for) {
        snprintf(t->after_uid, sizeof t->after_uid, "%s", wait_for->uid);
        t->after_msg = task;
        task = NULL;
        char m[300];
        snprintf(m, sizeof m, "Linear says %s blocks this: it's being worked on in \"%.100s\", so this starts when that thread's turn ends.", wait_for->linear_id, wait_for->title);
        log_c3(t, "info", m);
    } else {
        if (nb) {
            char m[300];
            snprintf(m, sizeof m, "Linear says this is blocked by %s%s%s, which %s done yet.", blockers[0], nb > 1 ? " and " : "", nb > 1 ? blockers[1] : "", nb > 1 ? "aren't" : "isn't");
            log_c3(t, "info", m);
        }
        send_text(t, task, NULL, NULL);
    }
    free(task);
    char title[200];   /* after the first message, which names the thread itself */
    snprintf(title, sizeof title, "%s: %s", t->linear_id, jstr(is, "title") ? jstr(is, "title") : "");
    u8_set(t->title, sizeof t->title, title);
    save_index();
    invalidate_chrome();
    linear_started(t);
}

static void lj_deliver(void *x)
{
    LinJob *j = x;
    Thread *t = j->tid ? thread_by_id(j->tid) : NULL;
    wchar_t w[300];
    switch (j->kind) {
    case LJ_CONNECT:
        if (j->ok) { _snwprintf(g_flash, 119, L"Linear: connected as %hs", j->result); save_index(); }
        else { g_linear_key[0] = 0; utf8_to_wbuf(j->err, w, 300); _snwprintf(g_flash, 119, L"Linear: %ls", w); }
        break;
    case LJ_START:
        if (j->ok) start_thread_from(j->data, g_cur);
        else { utf8_to_wbuf(j->err, w, 300); _snwprintf(g_flash, 119, L"Linear: %ls", w); }
        break;
    case LJ_IMPORT: {
        if (!j->ok) { utf8_to_wbuf(j->err, w, 300); _snwprintf(g_flash, 119, L"Linear: %ls", w); break; }
        int added = 0;
        const cJSON *is;
        cJSON_ArrayForEach(is, j->data) {
            const char *id = jstr(is, "identifier");
            if (!id) continue;
            BOOL have = backlog_has_linear(g_backlog, id);   /* already on the board (work/board_core) */
            for (int i = 0; i < g_nthreads; i++) if (!strcmp(g_threads[i]->linear_id, id)) have = TRUE;
            if (have) continue;
            char *task = linear_task_text(is);
            cJSON *card = backlog_add(&g_backlog, task, j->folder);
            cJSON_AddStringToObject(card, "linear", id);
            if (jstr(is, "url")) cJSON_AddStringToObject(card, "url", jstr(is, "url"));
            free(task);
            added++;
        }
        save_index();
        _snwprintf(g_flash, 119, L"Imported %d Linear issue%ls into the board's backlog", added, added == 1 ? L"" : L"s");
        if (g_boardwin) InvalidateRect(g_boardwin, NULL, FALSE);
        break;
    }
    case LJ_GH2LIN: case LJ_SPEC2LIN: {
        int n = 0;
        const cJSON *l;
        cJSON_ArrayForEach(l, j->data) { link_set(l->string, l->valuestring); n++; }
        save_index();
        char m[400];
        if (j->err[0] && !n) snprintf(m, sizeof m, "Linear: %s", j->err);
        else snprintf(m, sizeof m, "Linear: %d new issue%s in %s%s%s", n, n == 1 ? "" : "s", j->team, j->kind == LJ_GH2LIN ? " from GitHub" : " from the spec", n ? "" : " (everything was copied before)");
        if (t) log_c3(t, "info", m);
        utf8_to_wbuf(m, g_flash, 119);
        break;
    }
    case LJ_SUBSPEC: {   /* the issue's sub-issues, appended to SPEC.md (the ones not there yet) */
        if (!j->ok) { utf8_to_wbuf(j->err, w, 300); _snwprintf(g_flash, 119, L"Linear: %ls", w); break; }
        wchar_t p[MAX_PATH];
        wchar_t *wf = utf8_to_wide(j->folder);
        BOOL had = spec_path(wf ? wf : L".", p);
        free(wf);
        char *md = had ? read_file(p, NULL) : NULL;
        size_t cap = (md ? strlen(md) : 0) + 4096, len = 0;
        char *out = malloc(cap);
        len = (size_t)snprintf(out, cap, "%s", md ? md : "# Spec\n\n## Requirements\n");
        if (len && out[len - 1] != '\n') out[len++] = '\n', out[len] = 0;
        int added = 0;
        const cJSON *ch;
        cJSON_ArrayForEach(ch, cJSON_GetObjectItemCaseSensitive(cJSON_GetObjectItemCaseSensitive(j->data, "children"), "nodes")) {
            const char *id = jstr(ch, "identifier");
            if (!id || (md && strstr(md, id))) continue;
            const char *ty = jstr(cJSON_GetObjectItemCaseSensitive(ch, "state"), "type");
            if (len + 600 < cap) len += (size_t)snprintf(out + len, cap - len, "- [%c] %s: %s\n", ty && !strcmp(ty, "completed") ? 'x' : ' ', id, jstr(ch, "title") ? jstr(ch, "title") : "");
            added++;
        }
        if (added) write_text_file(p, out);
        free(out);
        free(md);
        char m[300];
        snprintf(m, sizeof m, "SPEC.md: %d sub-issue%s of %s added%s.", added, added == 1 ? "" : "s", j->ident, added ? "" : " (they were there already, or it has none)");
        if (t) log_c3(t, "info", m);
        utf8_to_wbuf(m, g_flash, 119);
        break;
    }
    case LJ_LIN2GH: {
        char m[500];
        if (j->ok) { char key[60]; snprintf(key, sizeof key, "lin:%s", j->ident); link_set(key, j->result); save_index(); snprintf(m, sizeof m, "GitHub: %s is now %s (linked on the Linear issue).", j->ident, j->result); }
        else snprintf(m, sizeof m, "GitHub: %s", j->err);
        if (t) log_c3(t, "info", m);
        utf8_to_wbuf(m, g_flash, 119);
        break;
    }
    case LJ_MOVE: case LJ_PR: case LJ_DONE: {
        if (!t) break;
        char m[600];
        if (j->kind == LJ_MOVE) snprintf(m, sizeof m, j->ok ? "Linear: %s is In Progress." : "Linear: couldn't move %s to In Progress (%s).", j->ident, j->err);
        else if (j->kind == LJ_PR) { if (!j->result[0]) break; snprintf(m, sizeof m, j->ok ? "Linear: %s has the pull request (%s) and is In Review." : "Linear: couldn't update %s (%s).", j->ident, j->ok ? j->result : j->err); }
        else snprintf(m, sizeof m, j->ok ? "Linear: %s is Done (with a summary comment)." : "Linear: couldn't mark %s Done (%s).", j->ident, j->err);
        log_c3(t, "info", m);
        break;
    }
    }
    g_flash_tick = GetTickCount();
    InvalidateRect(g_hwnd, &g_rc_status, FALSE);
    cJSON_Delete(j->data);
    cJSON_Delete(j->links);
    free(j);
}

/* ---- the write-backs, from the rest of c3code ---- */

void linear_started(Thread *t) { if (t && t->linear_id[0]) { LinJob *j = lj_new(LJ_MOVE, t); if (j) lj_go(j); } }

void linear_done(Thread *t)   /* Done, with what the last answer said */
{
    if (!t || !t->linear_id[0]) return;
    LinJob *j = lj_new(LJ_DONE, t);
    if (!j) return;
    int n = 0;
    char *storage = NULL, **v = log_lines(t, &n, &storage);
    int from = n - 1;
    while (from > 0 && !line_is_user(v[from])) from--;
    char *reply = n ? reply_text(v, from, n) : NULL;
    free(v);
    free(storage);
    { char *dc = linear_done_comment(t->wt_main[0] ? t->wt_branch : NULL, reply); snprintf(j->arg, sizeof j->arg, "%s", dc ? dc : "Done in c3code."); free(dc); }   /* (work/linear_api: c3code-server says it the same) */
    free(reply);
    lj_go(j);
}

static void linear_on_pushed(const Event *e, void *ctx)   /* after a push: the pull request onto the issue */
{
    (void)ctx;
    Thread *t = thread_by_id(e->thread);
    if (t && t->linear_id[0]) { LinJob *j = lj_new(LJ_PR, t); if (j) lj_go(j); }
}
__attribute__((constructor)) static void linear_listen(void) { ev_subscribe(EV_PUSHED, linear_on_pushed, NULL); }

/* ---- its commands ---- */

static const wchar_t *cmd_connect_label(Thread *t) { (void)t; return g_linear_key[0] ? L"Linear: change the API key\x2026" : L"Connect Linear\x2026"; }
static void cmd_connect_run(Thread *t)
{
    (void)t;
    wchar_t key[200] = L"";
    g_prompt_ok_label = L"Connect";
    BOOL ok = prompt_text(L"Connect Linear", L"A personal API key (Linear: Settings > Account > Security & access > Personal API keys). It's stored encrypted for your Windows account.", key, 200);
    g_prompt_ok_label = NULL;
    if (!ok || !key[0]) return;
    char *k = wide_to_utf8(key);
    SecureZeroMemory(key, sizeof key);
    char *sealed = k ? pl_protect(k) : NULL;
    if (!sealed) { free(k); return; }
    snprintf(g_linear_key, sizeof g_linear_key, "%s", sealed);
    free(sealed);
    LinJob *j = calloc(1, sizeof *j);
    j->kind = LJ_CONNECT;
    snprintf(j->c.key, sizeof j->c.key, "%s", k);
    snprintf(j->c.url, sizeof j->c.url, "%s", g_linear_url);
    SecureZeroMemory(k, strlen(k));
    free(k);
    wcscpy(g_flash, L"Linear: checking the key\x2026");
    g_flash_tick = GetTickCount();
    lj_go(j);
}
CMD(k_cmd_linear_connect, 64, NULL, L"issues from Linear onto the board; progress, pull requests and Done back to Linear", NULL, cmd_connect_label, NULL, NULL, cmd_connect_run)

static BOOL cmd_linear_when(Thread *t) { return t && g_linear_key[0]; }
static void cmd_work_run(Thread *t)
{
    wchar_t id[40] = L"";
    g_prompt_ok_label = L"Start";
    BOOL ok = prompt_text(L"Work on a Linear issue", L"Its id, like ENG-42. A thread starts with the issue (in its own worktree, in git), and the issue goes to In Progress.", id, 40);
    g_prompt_ok_label = NULL;
    if (!ok || !id[0]) return;
    LinJob *j = lj_new(LJ_START, t);
    if (!j) return;
    char *u = wide_to_utf8(id);
    snprintf(j->ident, sizeof j->ident, "%s", u ? u : "");
    for (char *c = j->ident; *c; c++) if (*c >= 'a' && *c <= 'z') *c -= 32;
    free(u);
    lj_go(j);
}
CMD(k_cmd_linear_work, 65, L"Work on a Linear issue\x2026", L"a thread with the issue and its comments; the issue moves along as the work does", NULL, NULL, NULL, cmd_linear_when, cmd_work_run)

static void cmd_import_run(Thread *t)
{
    wchar_t team[24] = L"";
    g_prompt_ok_label = L"Import";
    BOOL ok = prompt_text(L"Import Linear issues to the board", L"A team's key (like ENG) for its open issues; empty for the ones assigned to you.", team, 24);
    g_prompt_ok_label = NULL;
    if (!ok) return;
    LinJob *j = lj_new(LJ_IMPORT, t);
    if (!j) return;
    char *u = wide_to_utf8(team);
    snprintf(j->team, sizeof j->team, "%s", u ? u : "");
    free(u);
    if (g_bproj[0]) wset(j->folder, sizeof j->folder, g_bproj);
    else if (t->wt_main[0]) u8_set(j->folder, sizeof j->folder, t->wt_main);
    lj_go(j);
}
CMD(k_cmd_linear_import, 66, L"Import Linear issues to the board\x2026", L"yours, or a team's: each one a card in the backlog, ready to start", NULL, NULL, NULL, cmd_linear_when, cmd_import_run)

static BOOL cmd_done_when(Thread *t) { return t && t->linear_id[0] && g_linear_key[0]; }
static const wchar_t *cmd_done_label(Thread *t) { static wchar_t lab[80]; _snwprintf(lab, 79, L"Linear: mark %hs Done (with a summary)", t ? t->linear_id : ""); return lab; }
static void cmd_done_run(Thread *t) { linear_done(t); }
CMD(k_cmd_linear_done, 67, NULL, L"the issue moves to Done, with what the last answer said as a comment", NULL, cmd_done_label, NULL, cmd_done_when, cmd_done_run)

/* ---- copying between GitHub, the spec and Linear (each thing once: the links are kept) ---- */

static BOOL ask_team(const wchar_t *title, char *team, size_t cap)
{
    wchar_t w[24] = L"";
    g_prompt_ok_label = L"Copy";
    BOOL ok = prompt_text(title, L"The Linear team's key (like ENG).", w, 24);
    g_prompt_ok_label = NULL;
    if (!ok || !w[0]) return FALSE;
    char *u = wide_to_utf8(w);
    snprintf(team, cap, "%s", u ? u : "");
    for (char *c = team; *c; c++) if (*c >= 'a' && *c <= 'z') *c -= 32;
    free(u);
    return TRUE;
}

static void cmd_gh2lin_run(Thread *t)
{
    char team[24];
    if (!ask_team(L"Copy this repository's GitHub issues to Linear", team, sizeof team)) return;
    LinJob *j = lj_new(LJ_GH2LIN, t);
    if (!j) return;
    snprintf(j->team, sizeof j->team, "%s", team);
    j->links = g_issue_links ? cJSON_Duplicate(g_issue_links, 1) : cJSON_CreateObject();
    lj_go(j);
}
CMD(k_cmd_gh2lin, 68, L"Copy GitHub issues to Linear\x2026", L"this repository's open issues into a Linear team, each once, linked back (for repositories without Linear's GitHub sync)", NULL, NULL, NULL, cmd_linear_when, cmd_gh2lin_run)

static void cmd_lin2gh_run(Thread *t)
{
    wchar_t id[40] = L"";
    g_prompt_ok_label = L"Copy";
    BOOL ok = prompt_text(L"Copy a Linear issue to GitHub", L"Its id, like ENG-42. It becomes an issue in this repository, linked on the Linear issue.", id, 40);
    g_prompt_ok_label = NULL;
    if (!ok || !id[0]) return;
    LinJob *j = lj_new(LJ_LIN2GH, t);
    if (!j) return;
    char *u = wide_to_utf8(id);
    snprintf(j->ident, sizeof j->ident, "%s", u ? u : "");
    for (char *c = j->ident; *c; c++) if (*c >= 'a' && *c <= 'z') *c -= 32;
    free(u);
    char key[60];
    snprintf(key, sizeof key, "lin:%s", j->ident);
    if (link_of(key)) { wchar_t m[200]; _snwprintf(m, 199, L"%hs was copied before: %hs", j->ident, link_of(key)); wcscpy(g_flash, m); g_flash_tick = GetTickCount(); free(j); return; }
    wset(j->arg, sizeof j->arg, g_data_dir);   /* where the body file goes */
    lj_go(j);
}
CMD(k_cmd_lin2gh, 69, L"Copy a Linear issue to GitHub\x2026", L"an issue in this repository, with the Linear issue's description, linked both ways", NULL, NULL, NULL, cmd_linear_when, cmd_lin2gh_run)

static void cmd_spec2lin_run(Thread *t)
{
    wchar_t p[MAX_PATH];
    if (!spec_path(WT(t->folder), p)) { wcscpy(g_flash, L"This project has no SPEC.md"); g_flash_tick = GetTickCount(); return; }
    char team[24];
    if (!ask_team(L"Send the spec's open items to Linear", team, sizeof team)) return;
    LinJob *j = lj_new(LJ_SPEC2LIN, t);
    if (!j) return;
    snprintf(j->team, sizeof j->team, "%s", team);
    char *md = read_file(p, NULL);
    snprintf(j->arg, sizeof j->arg, "%s", md ? md : "");
    free(md);
    j->links = g_issue_links ? cJSON_Duplicate(g_issue_links, 1) : cJSON_CreateObject();
    lj_go(j);
}
static BOOL cmd_spec2lin_when(Thread *t) { SpecInfo s; return cmd_linear_when(t) && spec_read(WT(t->folder), &s) && s.next_line; }
CMD(k_cmd_spec2lin, 70, L"Send the spec's open items to Linear\x2026", L"each unticked item in SPEC.md becomes a Linear issue (once)", NULL, NULL, NULL, cmd_spec2lin_when, cmd_spec2lin_run)

static void cmd_subspec_run(Thread *t)
{
    wchar_t id[40] = L"";
    if (t && t->linear_id[0]) utf8_to_wbuf(t->linear_id, id, 40);
    g_prompt_ok_label = L"Add";
    BOOL ok = prompt_text(L"Add a Linear issue's sub-issues to the spec", L"Its id, like ENG-42. Each sub-issue becomes an item in SPEC.md (Work through the spec can then do them).", id, 40);
    g_prompt_ok_label = NULL;
    if (!ok || !id[0]) return;
    LinJob *j = lj_new(LJ_SUBSPEC, t);
    if (!j) return;
    char *u = wide_to_utf8(id);
    snprintf(j->ident, sizeof j->ident, "%s", u ? u : "");
    for (char *c = j->ident; *c; c++) if (*c >= 'a' && *c <= 'z') *c -= 32;
    free(u);
    lj_go(j);
}
CMD(k_cmd_subspec, 71, L"Add a Linear issue's sub-issues to the spec\x2026", L"each sub-issue an item in SPEC.md, ready for Work through the spec", NULL, NULL, NULL, cmd_linear_when, cmd_subspec_run)
