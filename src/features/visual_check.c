/* c3code: features/visual_check.c. Visual checks: a screenshot of the thread's running preview (headless Edge, or
 * Chrome), after a turn or on demand, kept in the thread; a chip hands it to the agent to check its own work. */
#include "app/c3.h"

BOOL g_visual_checks = TRUE;   /* a setting: after a turn, when a preview runs */

static BOOL find_browser(wchar_t *out)   /* Edge comes with Windows; Chrome will do */
{
    char p8[MAX_PATH * 3];
    if (pl_find_program("msedge", p8, sizeof p8) || pl_find_program("chrome", p8, sizeof p8)) { utf8_to_wbuf(p8, out, MAX_PATH); return TRUE; }
    static const struct { int csidl; const wchar_t *rel; } places[] = {
        { CSIDL_PROGRAM_FILESX86, L"Microsoft\\Edge\\Application\\msedge.exe" }, { CSIDL_PROGRAM_FILES, L"Microsoft\\Edge\\Application\\msedge.exe" },
        { CSIDL_PROGRAM_FILES, L"Google\\Chrome\\Application\\chrome.exe" }, { CSIDL_PROGRAM_FILESX86, L"Google\\Chrome\\Application\\chrome.exe" },
        { CSIDL_LOCAL_APPDATA, L"Google\\Chrome\\Application\\chrome.exe" } };
    for (size_t i = 0; i < sizeof places / sizeof places[0]; i++) {
        wchar_t base[MAX_PATH];
        if (FAILED(SHGetFolderPathW(NULL, places[i].csidl, NULL, 0, base))) continue;
        _snwprintf(out, MAX_PATH - 1, L"%ls\\%ls", base, places[i].rel);
        out[MAX_PATH - 1] = 0;
        if (GetFileAttributesW(out) != INVALID_FILE_ATTRIBUTES) return TRUE;
    }
    return FALSE;
}

typedef struct { int tid, port; BOOL quiet; wchar_t browser[MAX_PATH], shot[MAX_PATH]; BOOL ok; } ShotJob;
static void shot_deliver(void *arg);
static void shot_worker(void *arg)
{
    ShotJob *j = arg;
    if (j->quiet) Sleep(2000);   /* after a turn: give the dev server a moment to reload */
    char *b8 = wide_to_utf8(j->browser), *s8 = wide_to_utf8(j->shot), cmd[MAX_PATH * 7];
    snprintf(cmd, sizeof cmd, "\"%s\" --headless=new --disable-gpu --hide-scrollbars --window-size=1280,800 --screenshot=\"%s\" http://localhost:%d/",
             b8 ? b8 : "", s8 ? s8 : "", j->port);
    int code;
    free(pl_run(cmd, NULL, NULL, 1u << 16, 45000, &code));
    j->ok = GetFileAttributesW(j->shot) != INVALID_FILE_ATTRIBUTES;
    free(b8); free(s8);
    pl_post_main(shot_deliver, j);
}

static void shot_check_run(Thread *t)   /* the chip: the screenshot to the agent, to check its work */
{
    if (!t->offer_data) return;
    const char *m = "Here's a screenshot of the running preview after your changes. Check it against what you meant to build: "
                    "layout, text, anything broken or missing. Fix what's off, or say it looks right.";
    if (t->session.busy) { composer_set(m); attach_add(t, WT(t->offer_data), 0, 0); }
    else send_text(t, m, t->offer_data, NULL);
}

static void shot_deliver(void *arg)
{
    ShotJob *j = arg;
    Thread *t = thread_by_id(j->tid);
    if (t) {
        if (j->ok) {
            char line[MAX_PATH * 3 + 80], *s8 = wide_to_utf8(j->shot);
            snprintf(line, sizeof line, "Screenshot of the preview: %s", s8 ? s8 : "");
            log_c3(t, "info", line);
            if (!t->offer || t->offer == 6) offer_set(t, L"\x25B8  Ask the agent to check the screenshot", shot_check_run, s8);
            else free(s8);
        } else if (!j->quiet) log_c3(t, "error", "The screenshot didn't work: the browser didn't write one (is the preview running?).");
    }
    free(j);
}

void visual_check(Thread *t, BOOL quiet)   /* quiet: after a turn (no complaints) */
{
    if (!t) return;
    if (!t->preview_port) { if (!quiet) log_c3(t, "info", "Start the preview first (Ctrl+K > Start the preview): the screenshot is of it."); return; }
    ShotJob *j = calloc(1, sizeof *j);
    if (!find_browser(j->browser)) {
        if (!quiet) log_c3(t, "info", "Visual checks need Microsoft Edge (it comes with Windows) or Google Chrome, and neither was found.");
        free(j);
        return;
    }
    j->tid = t->id;
    j->port = t->preview_port;
    j->quiet = quiet;
    wchar_t dir[MAX_PATH];
    _snwprintf(dir, MAX_PATH - 1, L"%ls\\shots", g_data_dir);   /* %APPDATA%\c3code\shots */
    dir[MAX_PATH - 1] = 0;
    CreateDirectoryW(dir, NULL);
    _snwprintf(j->shot, MAX_PATH - 1, L"%ls\\%hs-%lld.png", dir, t->uid, (long long)time(NULL));
    j->shot[MAX_PATH - 1] = 0;
    pl_thread_start(shot_worker, j);
}

static BOOL visual_after_turn(Thread *t)   /* after a turn (AFTER_TURN): TRUE if it took the chip */
{
    if (!g_visual_checks || !t || !t->preview_port || t->scratch_for || t->loop_id || t->offer) return FALSE;
    visual_check(t, TRUE);
    return TRUE;
}

AFTER_TURN(k_at_visual, 10, visual_after_turn)   /* a running preview: its screenshot comes first */

static void shots_save(cJSON *st) { cJSON_AddBoolToObject(st, "visual_checks", g_visual_checks); }
static void shots_load(const cJSON *st) { const cJSON *v = cJSON_GetObjectItemCaseSensitive(st, "visual_checks"); if (cJSON_IsBool(v)) g_visual_checks = cJSON_IsTrue(v); }
SETTINGS_HOOK(k_sh_shots, shots_save, shots_load)

/* ---- its command and setting ---- */

static BOOL cmd_shot_when(Thread *t) { return t && t->preview_port; }
static void cmd_shot_run(Thread *t) { visual_check(t, FALSE); }
CMD(k_cmd_shot, 59, L"Take a screenshot of the preview", L"headless Edge; then the agent can check its own work", NULL, NULL, NULL, cmd_shot_when, cmd_shot_run)

static BOOL mi_shots_checked(const MenuCtx *c) { (void)c; return g_visual_checks; }
static void mi_shots_run(const MenuCtx *c) { (void)c; g_visual_checks = !g_visual_checks; save_index(); }
MENU_ITEM(k_mi_shots, MENU_SETTINGS, 48, L"Screenshot the preview after a turn", NULL, NULL, NULL, mi_shots_checked, mi_shots_run)
