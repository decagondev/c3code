#include "app/c3.h"

/* this file's own functions */
static const char *allow_match(const Thread *t, const char *cmd);
static BOOL mi_has_thread(const MenuCtx *c);
static void mi_allow_run(const MenuCtx *c);

/* c3code: work/allow_list.c. Part of the single translation unit built from src/main.c (see ARCHITECTURE.md). */

/* ---------- per-project allow list for command approvals ---------- */

void allow_key(const Thread *t, char *out, size_t cap)
{
    wchar_t key[MAX_PATH];
    proj_key(t->wt_main[0] ? WT(t->wt_main) : WT(t->folder), key);
    WideCharToMultiByte(CP_UTF8, 0, key, -1, out, (int)cap, NULL, NULL);
}

void allow_rule_for(const char *cmd, char *rule, size_t cap) { tu_rule_for_command(cmd, rule, cap); }   /* core/textutil */

static const char *allow_match(const Thread *t, const char *cmd)   /* the matching rule, or NULL */
{
    if (!g_allow || !cmd) return NULL;
    char key[MAX_PATH * 3];
    allow_key(t, key, sizeof key);
    const cJSON *r;
    cJSON_ArrayForEach(r, cJSON_GetObjectItemCaseSensitive(g_allow, key))
        if (cJSON_IsString(r) && tu_rule_matches(cmd, r->valuestring)) return r->valuestring;   /* core/textutil */
    return NULL;
}

void allow_add(const Thread *t, const char *rule)
{
    if (!rule || !*rule) return;
    if (!g_allow) g_allow = cJSON_CreateObject();
    char key[MAX_PATH * 3];
    allow_key(t, key, sizeof key);
    cJSON *arr = cJSON_GetObjectItemCaseSensitive(g_allow, key);
    if (!arr) arr = cJSON_AddArrayToObject(g_allow, key);
    const cJSON *r;
    cJSON_ArrayForEach(r, arr) if (cJSON_IsString(r) && !strcmp(r->valuestring, rule)) return;
    cJSON_AddItemToArray(arr, cJSON_CreateString(rule));
    save_index();
}

void allow_menu(Thread *t, POINT pt)   /* the project's allowed commands; choose one to remove it */
{
    char key[MAX_PATH * 3];
    allow_key(t, key, sizeof key);
    cJSON *arr = g_allow ? cJSON_GetObjectItemCaseSensitive(g_allow, key) : NULL;
    HMENU m = CreatePopupMenu();
    int n = cJSON_GetArraySize(arr);
    AppendMenuW(m, MF_STRING | MF_GRAYED, 0, n ? L"Approved automatically here (choose one to remove it):" : L"No commands are approved automatically here yet");
    for (int i = 0; i < n && i < 50; i++) {
        wchar_t *w = utf8_to_wide(cJSON_GetArrayItem(arr, i)->valuestring);
        AppendMenuW(m, MF_STRING, 1 + i, w ? w : L"");
        free(w);
    }
    int cmd = TrackPopupMenu(m, TPM_RETURNCMD | TPM_NONOTIFY, pt.x, pt.y, 0, g_hwnd, NULL);
    DestroyMenu(m);
    if (cmd >= 1 && cmd <= n) { cJSON_DeleteItemFromArray(arr, cmd - 1); save_index(); }
}

/* Approval requests for commands: answered at once when the project's allow list covers them. */
BOOL allow_auto(Thread *t)
{
    if (t->session.approval_file || t->session.q_kind || !t->session.approval_text) return FALSE;
    if (t->tn.appr.id && t->tn.appr.mcp) return FALSE;   /* an MCP tool's run (roadmap 79): the project's rules are for commands */
    const char *rule = allow_match(t, t->session.approval_text);
    if (!rule) return FALSE;
    char line[400];
    snprintf(line, sizeof line, "Approved automatically: this project allows `%s`.", rule);
    log_c3(t, "info", line);
    approval_answer(t, 0);
    return TRUE;
}

/* ---- its menu items (ui/menus.h) ---- */

static BOOL mi_has_thread(const MenuCtx *c) { return c->t != NULL; }
static void mi_allow_run(const MenuCtx *c) { if (c->t) allow_menu(c->t, c->pt); }
MENU_ITEM(k_mi_allow, MENU_PROJECT, 210, L"Allowed commands\x2026", NULL, NULL, mi_has_thread, NULL, mi_allow_run)
