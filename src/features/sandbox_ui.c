/* c3code: features/sandbox_ui.c. Setting up a project's sandbox policy (work/sandbox_policy). */
#include "app/c3.h"

static void cmd_sandbox_setup_run(Thread *t)   /* .c3code/sandbox.json, from a template, open in the editor */
{
    if (!t) return;
    wchar_t top[MAX_PATH], dir[MAX_PATH], file[MAX_PATH];
    if (!git_toplevel_w(WT(t->folder), top)) wcsncpy(top, WT(t->folder), MAX_PATH - 1);
    _snwprintf(dir, MAX_PATH - 1, L"%ls\\.c3code", top);
    _snwprintf(file, MAX_PATH - 1, L"%ls\\sandbox.json", dir);
    CreateDirectoryW(dir, NULL);
    if (GetFileAttributesW(file) == INVALID_FILE_ATTRIBUTES) {
        const char *tpl = "{\n  \"files\": \"project\",\n  \"network\": false,\n  \"strict\": false\n}\n";
        char *f8 = wide_to_utf8(file);
        if (f8) pl_write_file(f8, tpl, strlen(tpl));
        free(f8);
    }
    editor_open(t, file, 2);
    wcscpy(g_flash, L"files: \"project\" or \"anywhere\"; network: true or false; strict: refuse agents that can't be sandboxed");
    g_flash_tick = GetTickCount();
}
CMD(k_cmd_sandbox_setup, 68, L"Set up a sandbox policy\x2026", L".c3code/sandbox.json: what agents may touch, enforced by their own sandboxes", NULL, NULL, NULL, NULL, cmd_sandbox_setup_run)
