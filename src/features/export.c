#include "app/c3.h"
#include "work/tool_detail.h"

/* this file's own functions */
static void md_para(char **b, size_t *l, size_t *c);
static void md_block(char **b, size_t *l, size_t *c, const char *lang, const char *body);
static void md_quote(char **b, size_t *l, size_t *c, const char *prefix, const char *text);
static void md_tool(char **b, size_t *l, size_t *c, const char *name, const char *detail, const char *body, const char *lang);

/* c3code: features/export.c. Part of the single translation unit built from src/main.c (see ARCHITECTURE.md). */

/* ---------- export to Markdown ---------- */

static void md_para(char **b, size_t *l, size_t *c)   /* make sure a new paragraph starts after a blank line */
{
    if (!*l) return;
    if ((*b)[*l - 1] != '\n') md_add(b, l, c, "\n");
    if (*l < 2 || (*b)[*l - 2] != '\n') md_add(b, l, c, "\n");
}

static void md_block(char **b, size_t *l, size_t *c, const char *lang, const char *body)
{
    md_add(b, l, c, "\n```");
    md_add(b, l, c, lang ? lang : "");
    md_add(b, l, c, "\n");
    md_add(b, l, c, body);
    if (*body && body[strlen(body) - 1] != '\n') md_add(b, l, c, "\n");
    md_add(b, l, c, "```\n\n");
}

static void md_quote(char **b, size_t *l, size_t *c, const char *prefix, const char *text)
{
    md_add(b, l, c, "> ");
    md_add(b, l, c, prefix);
    for (const char *p = text; *p; p++) {
        if (*p == '\n') md_add(b, l, c, "\n> ");
        else buf_add(b, l, c, p, 1);
    }
    md_add(b, l, c, "\n\n");
}

static void md_tool(char **b, size_t *l, size_t *c, const char *name, const char *detail, const char *body, const char *lang)
{
    md_add(b, l, c, "- **");
    md_add(b, l, c, name ? name : "tool");
    md_add(b, l, c, "**");
    if (detail && *detail) {
        char line[400];
        first_line(detail, line, sizeof line, 300);
        md_add(b, l, c, " `");
        md_add(b, l, c, line);
        md_add(b, l, c, "`");
    }
    md_add(b, l, c, "\n");
    if (body && *body) md_block(b, l, c, lang, body);
}


char *thread_to_markdown(Thread *t) { return thread_to_markdown_range(t, 0, -1, TRUE); }

/* Events [from, to) as Markdown (to = -1: to the end). */
char *thread_to_markdown_range(Thread *t, int from, int to, BOOL header)
{
    char *b = NULL;
    size_t l = 0, c = 0;
    char *title = xstrdup(t->title), *folder = xstrdup(t->folder), head[MAX_PATH * 3 + 200];
    time_t now = time(NULL);
    char when[40];
    strftime(when, sizeof when, "%Y-%m-%d %H:%M", localtime(&now));
    snprintf(head, sizeof head, "# %s\n\n*%s \xC2\xB7 %s \xC2\xB7 exported %s*\n\n", title ? title : "Thread",
             k_prov_names_a[t->provider], folder ? folder : "", when);
    if (header) md_add(&b, &l, &c, head);
    free(title);
    free(folder);

    wchar_t path[MAX_PATH];
    thread_log_path(t, path);
    char *all = read_file(path, NULL);
    char agent[48];
    snprintf(agent, sizeof agent, "### %s\n\n", k_prov_names_a[t->provider]);
    BOOL need_header = FALSE;
    t->tool_pos = 0;
    memset(t->tools, 0, sizeof t->tools);
    int idx = -1;
    for (char *p = all; p && *p; ) {
        char *nl = strchr(p, '\n');
        if (nl) *nl = 0;
        if (*p) idx++;
        BOOL in_range = idx >= from && (to < 0 || idx < to);
        cJSON *j = (*p && in_range) ? cJSON_Parse(p) : NULL;
        if (j) {
            const char *c3 = jstr(j, "c3"), *type = jstr(j, "type"), *text = jstr(j, "text");
            if (!text) text = "";
            if (c3) {
                if (!strcmp(c3, "user")) {
                    md_para(&b, &l, &c);
                    const cJSON *tsv = cJSON_GetObjectItemCaseSensitive(j, "c3ts");
                    if (cJSON_IsNumber(tsv)) {
                        char tb[40], hb[64];
                        fmt_ts((long long)tsv->valuedouble, tb, sizeof tb, TRUE);
                        snprintf(hb, sizeof hb, "### You \xC2\xB7 %s\n\n", tb);
                        md_add(&b, &l, &c, hb);
                    } else md_add(&b, &l, &c, "### You\n\n");
                    md_add(&b, &l, &c, text);
                    md_add(&b, &l, &c, "\n\n");
                    const cJSON *im;
                    cJSON_ArrayForEach(im, cJSON_GetObjectItemCaseSensitive(j, "images")) {
                        if (!cJSON_IsString(im)) continue;
                        md_add(&b, &l, &c, "*[image: ");
                        md_add(&b, &l, &c, im->valuestring);
                        md_add(&b, &l, &c, "]*\n\n");
                    }
                    need_header = TRUE;
                } else if (!strcmp(c3, "text")) {
                    md_para(&b, &l, &c);
                    if (need_header) { md_add(&b, &l, &c, agent); need_header = FALSE; }
                    md_add(&b, &l, &c, text);
                    md_add(&b, &l, &c, "\n\n");
                } else if (!strcmp(c3, "shell")) {
                    md_para(&b, &l, &c);
                    md_add(&b, &l, &c, "### You ran\n");
                    md_block(&b, &l, &c, "sh", jstr(j, "cmd") ? jstr(j, "cmd") : "");
                    if (*text) md_block(&b, &l, &c, "", text);
                } else if (!strcmp(c3, "reasoning")) {
                    if (g_show_reasoning) {
                        if (need_header) { md_add(&b, &l, &c, agent); need_header = FALSE; }
                        md_quote(&b, &l, &c, "**Thinking:** ", text);
                    }
                } else if (!strcmp(c3, "tool")) {
                    md_tool(&b, &l, &c, jstr(j, "name"), jstr(j, "detail"), jstr(j, "body"), jstr(j, "lang"));
                } else if (!strcmp(c3, "undo")) {
                    md_add(&b, &l, &c, "*");
                    md_add(&b, &l, &c, text);
                    md_add(&b, &l, &c, "*\n\n");
                } else if (!strcmp(c3, "changes")) {
                    md_add(&b, &l, &c, "*");
                    md_add(&b, &l, &c, text);
                    md_add(&b, &l, &c, "*\n\n");
                } else if (!strcmp(c3, "tool_body") && jstr(j, "body")) {
                    md_block(&b, &l, &c, jstr(j, "lang"), jstr(j, "body"));
                } else if (!strcmp(c3, "plan")) {
                    md_add(&b, &l, &c, "- **Plan**\n");
                    const cJSON *e;
                    cJSON_ArrayForEach(e, cJSON_GetObjectItemCaseSensitive(j, "entries")) {
                        const char *st = jstr(e, "status"), *ct = jstr(e, "content");
                        if (!ct) continue;
                        md_add(&b, &l, &c, st && !strcmp(st, "completed") ? "  - [x] " : "  - [ ] ");
                        md_add(&b, &l, &c, ct);
                        md_add(&b, &l, &c, "\n");
                    }
                } else if (!strcmp(c3, "tool_result")) {
                    md_add(&b, &l, &c, "  - \xE2\x86\xB3 ");
                    md_add(&b, &l, &c, text);
                    md_add(&b, &l, &c, "\n");
                } else if (!strcmp(c3, "done")) {
                    md_add(&b, &l, &c, "\n*");
                    md_add(&b, &l, &c, text);
                    md_add(&b, &l, &c, "*\n\n---\n\n");
                } else if (!strcmp(c3, "error")) {
                    md_quote(&b, &l, &c, "\xE2\x9A\xA0 ", text);
                } else if (!strcmp(c3, "info")) {
                    md_add(&b, &l, &c, "*");
                    md_add(&b, &l, &c, text);
                    md_add(&b, &l, &c, "*\n\n");
                }
            } else if (type && !strcmp(type, "assistant")) {
                const cJSON *block;
                cJSON_ArrayForEach(block, jpath(j, "message.content")) {
                    const char *bt = jstr(block, "type");
                    if (!bt) continue;
                    if (!strcmp(bt, "text") && jstr(block, "text") && *jstr(block, "text")) {
                        md_para(&b, &l, &c);
                        if (need_header) { md_add(&b, &l, &c, agent); need_header = FALSE; }
                        md_add(&b, &l, &c, jstr(block, "text"));
                        md_add(&b, &l, &c, "\n\n");
                    } else if (!strcmp(bt, "thinking") && g_show_reasoning && jstr(block, "thinking")) {
                        if (need_header) { md_add(&b, &l, &c, agent); need_header = FALSE; }
                        md_quote(&b, &l, &c, "**Thinking:** ", jstr(block, "thinking"));
                    } else if (!strcmp(bt, "tool_use")) {
                        static const char *const keys[] = { "description", "file_path", "path", "pattern", "url", "query", "command", NULL };
                        const char *name = jstr(block, "name");
                        const cJSON *input = cJSON_GetObjectItemCaseSensitive(block, "input");
                        char own[400];
                        const char *detail = td_detail(name, input, keys, own, sizeof own);   /* (roadmap 82) */
                        remember_tool(t, jstr(block, "id"), name);
                        char *body = NULL;
                        size_t bl = 0, bc = 0;
                        const char *lang = "diff";
                        if (name && !strcmp(name, "Bash") && jstr(input, "command")) {
                            add_lines(&body, &bl, &bc, jstr(input, "command"), 0, 40);
                            lang = "sh";
                            if (detail == jstr(input, "command")) detail = NULL;
                        } else if (name && !strcmp(name, "Edit")) {
                            if (jstr(input, "old_string")) add_lines(&body, &bl, &bc, jstr(input, "old_string"), '-', 40);
                            if (jstr(input, "new_string")) add_lines(&body, &bl, &bc, jstr(input, "new_string"), '+', 40);
                        } else if (name && !strcmp(name, "Write") && jstr(input, "content")) {
                            add_lines(&body, &bl, &bc, jstr(input, "content"), '+', 40);
                        }
                        md_tool(&b, &l, &c, name, detail, body, lang);
                        free(body);
                    }
                }
            } else if (type && !strcmp(type, "user")) {
                const cJSON *block;
                cJSON_ArrayForEach(block, jpath(j, "message.content")) {
                    const char *bt = jstr(block, "type");
                    char summary[320];
                    BOOL err;
                    if (bt && !strcmp(bt, "tool_result") && tool_result_summary(t, block, summary, sizeof summary, &err)) {
                        md_add(&b, &l, &c, err ? "  - \xE2\x86\xB3 **error:** " : "  - \xE2\x86\xB3 ");
                        md_add(&b, &l, &c, summary);
                        md_add(&b, &l, &c, "\n");
                    }
                }
            } else if (type && !strcmp(type, "result")) {
                const cJSON *dur = cJSON_GetObjectItemCaseSensitive(j, "duration_ms");
                char buf[120];
                snprintf(buf, sizeof buf, "\n*Done in %.1fs*\n\n---\n\n", cJSON_IsNumber(dur) ? dur->valuedouble / 1000.0 : 0.0);
                md_add(&b, &l, &c, buf);
            }
            cJSON_Delete(j);
        }
        if (!nl) break;
        p = nl + 1;
    }
    free(all);
    if (!b) b = xstrdup("");
    while (l > 0 && (b[l - 1] == '\n')) b[--l] = 0;   /* no trailing blank lines on copies */
    if (header) md_add(&b, &l, &c, "\n");
    return b;
}

void export_thread(Thread *t)
{
    wchar_t file[MAX_PATH];
    size_t k = 0;
    for (const wchar_t *p = WT(t->title); *p && k < 80; p++)   /* a safe default file name */
        file[k++] = wcschr(L"\\/:*?\"<>|", *p) ? L'_' : *p;
    file[k] = 0;
    if (!k) wcscpy(file, L"thread");
    wcscat(file, L".md");
    OPENFILENAMEW of = { 0 };
    of.lStructSize = sizeof of;
    of.hwndOwner = g_hwnd;
    of.lpstrFilter = L"Markdown (*.md)\0*.md\0All files (*.*)\0*.*\0";
    of.lpstrFile = file;
    of.nMaxFile = MAX_PATH;
    of.lpstrInitialDir = WT(t->folder);
    of.lpstrDefExt = L"md";
    of.Flags = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
    if (!GetSaveFileNameW(&of)) return;
    char *md = thread_to_markdown(t);
    FILE *f = _wfopen(file, L"wb");
    if (f) {
        if (md) fputs(md, f);
        fclose(f);
        char *u = wide_to_utf8(file), msg[MAX_PATH * 3 + 32];
        snprintf(msg, sizeof msg, "Exported to %s", u ? u : "");
        log_c3(t, "info", msg);
        free(u);
    } else {
        MessageBoxW(g_hwnd, L"Couldn't write that file.", APP_TITLE, MB_ICONWARNING);
    }
    free(md);
}



void toggle_reasoning(void)
{
    g_show_reasoning = !g_show_reasoning;
    g_render_gen++;   /* every transcript re-renders (now for the current one, later for the rest) */
    save_index();
    if (g_cur && g_cur->view.edit) thread_render_all(g_cur);
    wcscpy(g_flash, g_show_reasoning ? L"Reasoning shown  (Ctrl+Shift+R to hide)" : L"Reasoning hidden  (Ctrl+Shift+R to show)");
    g_flash_tick = GetTickCount();
    InvalidateRect(g_hwnd, &g_rc_status, FALSE);
}

void thread_context_menu(Thread *t, POINT screen_pt, BOOL from_tab)
{
    HMENU m = CreatePopupMenu();
    if (tab_index(t) < 0) AppendMenuW(m, MF_STRING, IDM_OPEN, L"Open");
    AppendMenuW(m, MF_STRING, IDM_RENAME, L"Rename");
    AppendMenuW(m, MF_STRING, IDM_PIN, t->pinned ? L"Unpin" : L"Pin to top");
    {
        HMENU lm = CreatePopupMenu();
        AppendMenuW(lm, MF_STRING | (!t->label ? MF_CHECKED : 0), IDM_LABEL_BASE, L"None");
        for (int k = 1; k < 6; k++) AppendMenuW(lm, MF_STRING | (t->label == k ? MF_CHECKED : 0), IDM_LABEL_BASE + k, k_label_names[k]);
        AppendMenuW(m, MF_POPUP, (UINT_PTR)lm, L"Label");
    }
    AppendMenuW(m, MF_STRING, IDM_NEW_HERE, L"New thread in this folder");
    if (t->wt_main[0]) {   /* an isolated worktree: ways to finish it */
        wchar_t lab2[160], *bb = utf8_to_wide(t->wt_base[0] ? t->wt_base : "the main branch");
        _snwprintf(lab2, 159, L"Merge into %ls", bb ? bb : L"");
        lab2[159] = 0;
        free(bb);
        AppendMenuW(m, MF_STRING | (t->session.busy ? MF_GRAYED : 0), IDM_WT_MERGE, lab2);
        AppendMenuW(m, MF_STRING | (t->session.busy ? MF_GRAYED : 0), IDM_WT_PR, L"Push and open a pull request\x2026");
        AppendMenuW(m, MF_STRING, IDM_WT_DISCARD, L"Discard the worktree\x2026");
    }
    if (IS_ACP(t->provider))   /* ACP v1 has no fork: a copy would show history the agent doesn't have */
        AppendMenuW(m, MF_STRING | MF_GRAYED, IDM_FORK, L"Fork thread (not supported by this agent)");
    else
    AppendMenuW(m, MF_STRING | (t->session.id[0] && !t->session.busy ? 0 : MF_GRAYED), IDM_FORK,
                t->session.busy ? L"Fork thread (after this turn)" : L"Fork thread");
    AppendMenuW(m, MF_STRING, IDM_OPEN_FOLDER, L"Open project in\x2026");
    AppendMenuW(m, MF_STRING | (t->has_messages ? 0 : MF_GRAYED), IDM_EXPORT, L"Export as Markdown\x2026");
    AppendMenuW(m, MF_SEPARATOR, 0, NULL);
    if (t->session.busy && t->session.agent.running)
        AppendMenuW(m, MF_STRING | (t->session.interrupt_tick ? MF_GRAYED : 0), IDM_INTERRUPT, L"Interrupt turn\tEsc");
    if (t->nqueue) {
        wchar_t q[64];
        _snwprintf(q, 63, L"Discard %d queued message%ls", t->nqueue, t->nqueue == 1 ? L"" : L"s");
        q[63] = 0;
        AppendMenuW(m, MF_STRING, IDM_CLEAR_QUEUE, q);
    }
    if (t->session.agent.running) AppendMenuW(m, MF_STRING, IDM_STOP, L"End session");
    if (t->stashed) AppendMenuW(m, MF_STRING, IDM_UNSTASH, L"Unstash");
    else if (!t->archived) AppendMenuW(m, MF_STRING, IDM_STASH, L"Stash");
    if (t->archived) AppendMenuW(m, MF_STRING, IDM_UNARCHIVE, L"Unarchive");
    else AppendMenuW(m, MF_STRING, IDM_ARCHIVE, L"Archive");
    if (tab_index(t) >= 0) {
        AppendMenuW(m, MF_STRING, IDM_CLOSE_TAB, L"Close tab\tCtrl+W");
        if (from_tab) {   /* tab strip housekeeping */
            AppendMenuW(m, MF_STRING | (g_ntabs > 1 ? 0 : MF_GRAYED), IDM_CLOSE_OTHERS, L"Close other tabs");
            AppendMenuW(m, MF_STRING | (tab_index(t) < g_ntabs - 1 ? 0 : MF_GRAYED), IDM_CLOSE_RIGHT, L"Close tabs to the right");
        }
    }
    AppendMenuW(m, MF_SEPARATOR, 0, NULL);
    AppendMenuW(m, MF_STRING, IDM_DELETE, L"Delete\x2026");
    int cmd = TrackPopupMenu(m, TPM_RETURNCMD | TPM_RIGHTBUTTON | TPM_NONOTIFY, screen_pt.x, screen_pt.y, 0, g_hwnd, NULL);
    DestroyMenu(m);
    int id = t->id;
    switch (cmd) {
    case IDM_OPEN:        thread_select(t); break;
    case IDM_RENAME:      if (from_tab) thread_select(t); begin_rename(t); break;
    case IDM_NEW_HERE: {
        Thread *n = thread_new(WT(t->folder), t->mode, t->provider);
        if (n) { strcpy(n->model_sel, t->model_sel); strcpy(n->effort_sel, t->effort_sel); }
        if (n) { tab_open(n); thread_select(n); }
        break;
    }
    case IDM_OPEN_FOLDER: {
        POINT op;
        GetCursorPos(&op);
        open_project_menu(t, op);
        break;
    }
    case IDM_INTERRUPT:   interrupt_turn(t); break;
    case IDM_EXPORT:      export_thread(t); break;
    case IDM_FORK:        thread_fork(t); break;
    case IDM_PIN:
        t->pinned = !t->pinned;
        t->pinned_at = now_unix();
        save_index();
        invalidate_chrome();
        break;
    case IDM_CLEAR_QUEUE: clear_queue(t); log_c3(t, "info", "Discarded queued messages"); invalidate_chrome(); break;
    case IDM_STOP:        end_session(t); break;
    case IDM_STASH:       thread_set_flags(t, 1, -1); break;
    case IDM_UNSTASH:     thread_set_flags(t, 0, -1); break;
    case IDM_ARCHIVE:     thread_set_flags(t, 0, 1); break;
    case IDM_UNARCHIVE:   thread_set_flags(t, -1, 0); break;
    case IDM_CLOSE_TAB:   tab_close(t); break;
    case IDM_LABEL_BASE: case IDM_LABEL_BASE + 1: case IDM_LABEL_BASE + 2: case IDM_LABEL_BASE + 3: case IDM_LABEL_BASE + 4: case IDM_LABEL_BASE + 5:
        t->label = cmd - IDM_LABEL_BASE;
        save_index();
        invalidate_chrome();
        break;
    case IDM_WT_MERGE:    worktree_merge(t); break;
    case IDM_WT_PR:       worktree_pr(t); break;
    case IDM_WT_DISCARD:  worktree_discard(t); break;
    case IDM_CLOSE_OTHERS:
    case IDM_CLOSE_RIGHT: {   /* closing a tab only hides it; the threads stay in the sidebar */
        Thread *keep[MAX_THREADS];
        int n = 0, at = tab_index(t);
        for (int i = 0; i < g_ntabs; i++)
            if (g_tabs_list[i] != t && (cmd == IDM_CLOSE_OTHERS || i > at)) keep[n++] = g_tabs_list[i];
        thread_select(t);
        for (int i = 0; i < n; i++) tab_close(keep[i]);
        break;
    }
    case IDM_DELETE:      thread_delete(t); break;
    }
    (void)id;
}
