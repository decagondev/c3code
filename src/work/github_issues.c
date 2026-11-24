#include "app/c3.h"

/* c3code: work/github_issues.c. Part of the single translation unit built from src/main.c (see ARCHITECTURE.md). */

/* ---------- GitHub issues on the board ---------- */

void board_import_issues(void)
{
    Thread *t = g_cur;
    if (!t) return;
    const wchar_t *folder = g_bproj[0] ? g_bproj : t->wt_main[0] ? WT(t->wt_main) : WT(t->folder);
    SetCursor(LoadCursorW(NULL, (LPCWSTR)IDC_WAIT));
    wchar_t cmd[] = L"gh issue list --state open --limit 50 --json number,title,body,url";
    DWORD code = 1;
    char *o = run_capture(cmd, folder, 4 << 20, 60000, &code);
    cJSON *arr = code == 0 && o ? cJSON_Parse(o) : NULL;
    if (!cJSON_IsArray(arr)) {
        wchar_t msg[600], *wo = utf8_to_wide(o && *o ? o : "gh isn't installed or isn't signed in");
        _snwprintf(msg, 599, L"Couldn't list GitHub issues. This needs the GitHub CLI (gh), signed in, in a GitHub repository.\n\n%ls", wo ? wo : L"");
        msg[599] = 0;
        free(wo);
        MessageBoxW(g_boardwin ? g_boardwin : g_hwnd, msg, APP_TITLE, MB_ICONINFORMATION);
        free(o);
        cJSON_Delete(arr);
        return;
    }
    free(o);
    char *fu = wide_to_utf8(folder);
    int added = 0;
    const cJSON *it;
    cJSON_ArrayForEach(it, arr) {
        const cJSON *num = cJSON_GetObjectItemCaseSensitive(it, "number");
        if (!cJSON_IsNumber(num)) continue;
        BOOL have = backlog_has_issue(g_backlog, num->valueint);   /* already on the board (work/board_core) */
        for (int i = 0; i < g_nthreads; i++) if (g_threads[i]->issue == num->valueint) have = TRUE;
        if (have) continue;
        const char *body = jstr(it, "body") ? jstr(it, "body") : "";
        size_t cap = strlen(body) + 600;
        char *task = malloc(cap);
        snprintf(task, cap, "Fix GitHub issue #%d: %s\n\n%.3000s\n\nWhen you commit, include \"Fixes #%d\" in the commit message so the issue is linked and "
                 "closes when this is merged. Add or update a test.", num->valueint, jstr(it, "title") ? jstr(it, "title") : "", body, num->valueint);
        cJSON *card = backlog_add(&g_backlog, task, fu ? fu : "");
        cJSON_AddNumberToObject(card, "issue", num->valueint);
        if (jstr(it, "url")) cJSON_AddStringToObject(card, "url", jstr(it, "url"));
        free(task);
        added++;
    }
    free(fu);
    cJSON_Delete(arr);
    save_index();
    _snwprintf(g_flash, 119, L"Imported %d GitHub issue%ls into the backlog", added, added == 1 ? L"" : L"s");
    g_flash[119] = 0;
    g_flash_tick = GetTickCount();
    if (g_boardwin) InvalidateRect(g_boardwin, NULL, FALSE);
}

void issue_close_offer(Thread *t)   /* the card reached Done: comment on and close its issue? */
{
    if (!t->issue) return;
    wchar_t q[300];
    _snwprintf(q, 299, L"Close GitHub issue #%d with a comment saying it's done (gh issue close)?", t->issue);
    q[299] = 0;
    if (MessageBoxW(g_boardwin ? g_boardwin : g_hwnd, q, APP_TITLE, MB_ICONQUESTION | MB_YESNO) != IDYES) return;
    wchar_t cmd[400], *wb = utf8_to_wide(t->wt_branch[0] ? t->wt_branch : "");
    _snwprintf(cmd, 399, L"gh issue close %d --comment \"Done in c3code%ls%ls.\"", t->issue, wb && *wb ? L" on branch " : L"", wb ? wb : L"");
    cmd[399] = 0;
    free(wb);
    DWORD code = 1;
    char *o = run_capture(cmd, t->wt_main[0] ? WT(t->wt_main) : WT(t->folder), 1 << 16, 60000, &code);
    char line[300];
    if (code == 0) snprintf(line, sizeof line, "Closed GitHub issue #%d.", t->issue);
    else snprintf(line, sizeof line, "Couldn't close issue #%d: %.200s", t->issue, o ? o : "gh failed");
    log_c3(t, code == 0 ? "info" : "error", line);
    free(o);
}
