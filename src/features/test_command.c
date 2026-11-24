/* c3code: features/test_command.c. Setting a project's test command (it runs after turns that change files:
 * work/project_tests.c). Starts from a guess based on the project's files. */
#include "app/c3.h"

static void cmd_tests_set_run(Thread *t)
{
    if (!t) return;
    wchar_t cur[600] = L"";
    const char *have = projset_get(t, "test_command");
    if (have) utf8_to_wbuf(have, cur, 600);
    else { wchar_t top[MAX_PATH]; utf8_to_wbuf(tests_guess(git_toplevel_w(WT(t->folder), top) ? top : WT(t->folder)), cur, 600); }
    g_prompt_ok_label = L"Use it";
    BOOL ok = prompt_text(L"The test command for this project", L"It runs after each turn that changes files; the result goes into the thread. Empty: none.", cur, 600);
    g_prompt_ok_label = NULL;
    if (!ok) return;
    char *u = wide_to_utf8(cur);
    projset_set(t, "test_command", u && *u ? u : NULL);
    wcscpy(g_flash, u && *u ? L"Tests will run after each turn that changes files" : L"No test command for this project");
    g_flash_tick = GetTickCount();
    InvalidateRect(g_hwnd, &g_rc_status, FALSE);
    free(u);
}
static BOOL cmd_tests_set_when(Thread *t) { return t != NULL; }
static const wchar_t *cmd_tests_set_label(Thread *t)
{
    static wchar_t lab[200];
    const char *c = t ? projset_get(t, "test_command") : NULL;
    if (c) { wchar_t w[150]; utf8_to_wbuf(c, w, 150); _snwprintf(lab, 199, L"Test command for this project: %ls\x2026", w); }
    else wcscpy(lab, L"Set the test command for this project\x2026");
    return lab;
}
CMD(k_cmd_tests_set, 53, NULL, L"it runs after each turn that changes files, and the thread records the result", NULL, cmd_tests_set_label, NULL, cmd_tests_set_when, cmd_tests_set_run)
