/* c3code: features/done_ui.c. The definition of done's face (work/project_tests.c does the work): setting it up, and the
 * chip when its fix rounds are used up. */
#include "app/c3.h"

static void fix_chip_run(Thread *t)   /* "Fix the failing checks": the report, to the agent */
{
    if (!t->offer_data) return;
    char *rep = xstrdup(t->offer_data);
    t->offer = 0;
    free(t->offer_data);
    t->offer_data = NULL;
    if (t == g_cur) update_attach_ui();
    t->done_sending = TRUE;
    send_text(t, rep, NULL, NULL);
    t->done_sending = FALSE;
    free(rep);
}

static void on_done_failed(const Event *e, void *ctx)
{
    (void)ctx;
    Thread *t = thread_by_id(e->thread);
    if (t && !t->offer && e->text) offer_set(t, L"\x25B8  Fix the failing checks", fix_chip_run, xstrdup(e->text));
}
__attribute__((constructor)) static void done_ui_listen(void) { ev_subscribe(EV_DONE_FAILED, on_done_failed, NULL); }

/* ---- setting it up ---- */

static void cmd_done_setup_run(Thread *t)   /* .c3code/done.json, from a template (with the test command, if there is one) */
{
    if (!t) return;
    wchar_t top[MAX_PATH], dir[MAX_PATH], file[MAX_PATH];
    if (!git_toplevel_w(WT(t->folder), top)) wcsncpy(top, WT(t->folder), MAX_PATH - 1);
    _snwprintf(dir, MAX_PATH - 1, L"%ls\\.c3code", top);
    _snwprintf(file, MAX_PATH - 1, L"%ls\\done.json", dir);
    CreateDirectoryW(dir, NULL);
    if (GetFileAttributesW(file) == INVALID_FILE_ATTRIBUTES) {
        const char *cmd = projset_get(t, "test_command");
        char tpl[1200];
        snprintf(tpl, sizeof tpl, "{\n  \"checks\": [\n    { \"name\": \"tests\", \"run\": \"%s\" }\n  ],\n  \"fix_rounds\": 1\n}\n", cmd ? cmd : "npm test");
        char *f8 = wide_to_utf8(file);
        if (f8) pl_write_file(f8, tpl, strlen(tpl));
        free(f8);
    }
    editor_open(t, file, 3);
    wcscpy(g_flash, L"The checks that make a turn done: add lint, types, build... (commit it to share it with your team)");
    g_flash_tick = GetTickCount();
}
CMD(k_cmd_done_setup, 64, L"Set up a definition of done\x2026", L"the checks every turn must pass: .c3code/done.json in the repository", NULL, NULL, NULL, NULL, cmd_done_setup_run)
