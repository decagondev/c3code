/* c3code: ui/keymap_desktop.c. The desktop's keys: named actions with defaults, overridden by keys.json (the same file
 * and format as c3 tui's: shared names mean the same thing), and "command:<name>" binding any Ctrl+K command. A binding
 * needs Ctrl, Alt or a function key (a plain key would stop you typing it); a key taken twice is refused, with why. */
#include "app/c3.h"
#include "tui/keymap.h"

static void a_palette(void) { pal_open(); }
static void a_new(void) { thread_new_and_select(); }
static void a_new_like(void) { thread_new_like(g_cur); }
static void a_close(void) { if (g_cur) tab_close(g_cur); }
static void a_find(void) { find_open(); }
static void a_history(void) { history_open(); }
static void a_help(void) { cheatsheet_open(); }
static void a_needs(void) { jump_needs_you(); }
static void a_board(void) { board_open(); }
static void a_bookmarks(void) { bookmarks_menu(g_cur); }
static void a_inbox(void) { inbox_open(); }
static void a_terminal(void) { terminal_open(g_cur); }
static void a_split(void) { split_toggle(); }
static void a_models(void) { show_model_menu(); }
static void a_modes(void) { show_mode_menu(); }
static void a_sharpen(void) { sharpen_prompt(g_cur); }
static void a_reasoning(void) { toggle_reasoning(); }
static void a_focus(void) { focus_toggle(); }
static void a_outline(void) { const Command *c = NULL; for (int i = 0; i < cmd_count() && !c; i++) { const Command *x = cmd_at(i); if (x && x->label && !wcscmp(x->label, L"Outline of this thread")) c = x; } if (c && (!c->when || c->when(g_cur))) c->run(g_cur); }
static void a_filter(void) { if (g_sb_filter) { SetFocus(g_sb_filter); SendMessageW(g_sb_filter, EM_SETSEL, 0, -1); } }

typedef struct { const char *name, *desc, *def; void (*run)(void); } DAction;
static const DAction k_act[] = {   /* names shared with c3 tui mean the same there */
    { "palette", "All commands", "Ctrl+K", a_palette }, { "new_thread", "Start a thread", "Ctrl+N", a_new },
    { "new_like", "A new thread like this one", "Ctrl+Shift+N", a_new_like }, { "close_thread", "Close the thread", "Ctrl+W", a_close },
    { "find", "Find in the thread", "Ctrl+F", a_find }, { "history", "What you sent before", "Ctrl+R", a_history },
    { "help", "What can I do here?", "F1", a_help }, { "next_waiting", "Next thread that needs you", "Ctrl+J", a_needs },
    { "board", "The board", "Ctrl+Shift+B", a_board }, { "bookmarks", "Bookmarks", "Ctrl+B", a_bookmarks },
    { "inbox", "Everything that needs you", "Ctrl+Shift+A", a_inbox }, { "terminal", "The terminal", "Ctrl+Shift+`", a_terminal },
    { "split", "Two threads side by side", "Ctrl+\\", a_split }, { "models", "Switch the model", "Ctrl+M", a_models },
    { "modes", "Switch the mode", "Ctrl+Shift+M", a_modes }, { "sharpen", "Sharpen the prompt", "Ctrl+Shift+S", a_sharpen },
    { "reasoning", "Show or hide reasoning", "Ctrl+Shift+R", a_reasoning }, { "focus_mode", "Focus mode", "F11", a_focus },
    { "filter_threads", "Filter the threads", "Ctrl+P", a_filter }, { "outline", "The outline of this thread", "Ctrl+Shift+O", a_outline } };
#define NACT ((int)(sizeof k_act / sizeof k_act[0]))
static const char *k_tui_only[] = { "quit", "stop", "sidebar", "approval", "review", "prev_thread", "next_thread", "focus_next", "focus_prev", "spending" };

static TermKey g_key[NACT];
static char g_label[NACT][32];
typedef struct { TermKey key; char label[32]; const Command *cmd; } CmdBind;
static CmdBind g_cmdb[32];
static int g_ncmdb, g_loaded;
static char g_problems[600];

static int same(const TermKey *a, const TermKey *b) { return a->key == b->key && a->mods == b->mods && (a->key != K_CHAR || a->ch == b->ch); }
static int allowed(const TermKey *k) { return (k->mods & (KM_CTRL | KM_ALT)) || (k->key >= K_F1 && k->key <= K_F12); }

static int taken(const TermKey *k, int except_action, int except_cmd)   /* by an action or a command binding */
{
    for (int i = 0; i < NACT; i++) if (i != except_action && g_key[i].key && same(&g_key[i], k)) return 1;
    for (int i = 0; i < g_ncmdb; i++) if (i != except_cmd && same(&g_cmdb[i].key, k)) return 1;
    return 0;
}

static void label_norm(const wchar_t *in, char *out, size_t cap)   /* lower case, no apostrophes, no trailing "..." */
{
    char *u = wide_to_utf8(in);
    size_t k = 0;
    for (const char *p = u ? u : ""; *p && k + 1 < cap; p++) {
        if (*p == '\'' || !strncmp(p, "\xE2\x80\x99", 3)) { if (*p != '\'') p += 2; continue; }
        if (!strncmp(p, "\xE2\x80\xA6", 3)) { p += 2; continue; }
        out[k++] = (char)(*p >= 'A' && *p <= 'Z' ? *p + 32 : *p);
    }
    while (k && (out[k - 1] == '.' || out[k - 1] == ' ')) k--;
    out[k] = 0;
    free(u);
}

static void note(const char *fmt, const char *a, const char *b)
{
    size_t L = strlen(g_problems);
    if (L + 120 < sizeof g_problems) snprintf(g_problems + L, sizeof g_problems - L, "%s", L ? "; " : "");
    L = strlen(g_problems);
    if (L + 120 < sizeof g_problems) snprintf(g_problems + L, sizeof g_problems - L, fmt, a, b);
}

static void keys_path(wchar_t *out, int which)   /* 0: %APPDATA%\c3code\keys.json; 1: ~/.config/c3code/keys.json (c3 tui's place) */
{
    if (!which) _snwprintf(out, MAX_PATH - 1, L"%ls\\keys.json", g_data_dir);
    else { const wchar_t *h = _wgetenv(L"USERPROFILE"); _snwprintf(out, MAX_PATH - 1, L"%ls\\.config\\c3code\\keys.json", h ? h : L"."); }
    out[MAX_PATH - 1] = 0;
}

void keymap_desktop_load(void)
{
    g_loaded = 1;
    g_ncmdb = 0;
    g_problems[0] = 0;
    for (int i = 0; i < NACT; i++) { key_parse(k_act[i].def, &g_key[i]); snprintf(g_label[i], sizeof g_label[i], "%s", k_act[i].def); }
    wchar_t p[MAX_PATH];
    char *json = NULL;
    for (int w = 0; w < 2 && !json; w++) { keys_path(p, w); char *p8 = wide_to_utf8(p); json = p8 ? pl_read_file(p8, NULL) : NULL; free(p8); }
    if (!json) return;
    cJSON *j = cJSON_Parse(json), *v;
    free(json);
    if (!j) { note("keys.json isn't valid JSON%s%s", "", ""); return; }
    cJSON_ArrayForEach(v, j) {
        TermKey k;
        if (!cJSON_IsString(v) || !key_parse(v->valuestring, &k)) { note("%s: \"%s\" isn't a key", v->string, cJSON_IsString(v) ? v->valuestring : "?"); continue; }
        if (!allowed(&k)) { note("%s: %s needs Ctrl, Alt or a function key (a plain key would stop you typing it)", v->string, v->valuestring); continue; }
        if (!strncmp(v->string, "command:", 8)) {   /* any Ctrl+K command, by its name */
            char want[200], have[200];
            snprintf(want, sizeof want, "%s", v->string + 8);
            wchar_t *ww = utf8_to_wide(want);
            label_norm(ww ? ww : L"", want, sizeof want);
            free(ww);
            const Command *found = NULL;
            for (int i = 0; i < cmd_count() && !found; i++) { const Command *c = cmd_at(i); if (c && c->label) { label_norm(c->label, have, sizeof have); if (!strcmp(have, want)) found = c; } }
            if (!found) { note("%s: there's no command called that%s", v->string, ""); continue; }
            if (taken(&k, -1, -1)) { note("%s: %s is taken", v->string, v->valuestring); continue; }
            if (g_ncmdb < 32) { g_cmdb[g_ncmdb].key = k; snprintf(g_cmdb[g_ncmdb].label, sizeof g_cmdb[0].label, "%s", v->valuestring); g_cmdb[g_ncmdb++].cmd = found; }
            continue;
        }
        int a = 0;
        while (a < NACT && strcmp(k_act[a].name, v->string)) a++;
        if (a == NACT) {
            int tui = 0;
            for (size_t t = 0; t < sizeof k_tui_only / sizeof k_tui_only[0]; t++) if (!strcmp(k_tui_only[t], v->string)) tui = 1;
            if (!tui) note("%s: no such action%s", v->string, "");   /* c3 tui's own: fine, not ours */
            continue;
        }
        if (taken(&k, a, -1)) { note("%s: %s is taken", v->string, v->valuestring); continue; }
        g_key[a] = k;
        snprintf(g_label[a], sizeof g_label[a], "%s", v->valuestring);
    }
    cJSON_Delete(j);
}

const char *keymap_desktop_problems(void) { return g_problems; }

static int from_msg(const MSG *m, TermKey *k)   /* a key press as the keymap sees it */
{
    memset(k, 0, sizeof *k);
    int ctrl = GetKeyState(VK_CONTROL) & 0x8000, alt = GetKeyState(VK_MENU) & 0x8000, shift = GetKeyState(VK_SHIFT) & 0x8000;
    WPARAM vk = m->wParam;
    k->mods = (ctrl ? KM_CTRL : 0) | (alt ? KM_ALT : 0) | (shift ? KM_SHIFT : 0);
    if (vk >= 'A' && vk <= 'Z') { k->key = K_CHAR; k->ch = (uint32_t)(vk - 'A' + 'a'); }
    else if (vk >= '0' && vk <= '9') { k->key = K_CHAR; k->ch = (uint32_t)vk; }
    else if (vk >= VK_F1 && vk <= VK_F12) k->key = K_F1 + (int)(vk - VK_F1);
    else if (vk == VK_OEM_3) { k->key = K_CHAR; k->ch = '`'; }
    else if (vk == VK_OEM_5) { k->key = K_CHAR; k->ch = '\\'; }
    else if (vk == VK_OEM_2) { k->key = K_CHAR; k->ch = '/'; }
    else if (vk == VK_UP || vk == VK_DOWN || vk == VK_LEFT || vk == VK_RIGHT) k->key = vk == VK_UP ? K_UP : vk == VK_DOWN ? K_DOWN : vk == VK_LEFT ? K_LEFT : K_RIGHT;
    else if (vk == VK_RETURN) k->key = K_ENTER;
    else return 0;
    return allowed(k);
}

BOOL keymap_desktop_dispatch(const MSG *m)   /* from the window's key filter: TRUE if a binding took it */
{
    if (m->message != WM_KEYDOWN && m->message != WM_SYSKEYDOWN) return FALSE;
    if (!g_loaded) keymap_desktop_load();
    TermKey k;
    if (!from_msg(m, &k)) return FALSE;
    for (int i = 0; i < g_ncmdb; i++) if (same(&g_cmdb[i].key, &k)) {   /* a command you bound */
        const Command *c = g_cmdb[i].cmd;
        if (c->when && !c->when(g_cur)) return TRUE;
        if (c->run_ctx) c->run_ctx(g_cur, c->ctx); else if (c->run) c->run(g_cur);
        return TRUE;
    }
    for (int a = 0; a < NACT; a++) if (g_key[a].key && same(&g_key[a], &k)) { k_act[a].run(); return TRUE; }
    return FALSE;
}

const char *keymap_desktop_key_for(const Command *c)   /* a command's key, as bound now (NULL: none) */
{
    for (int i = 0; i < g_ncmdb; i++) if (g_cmdb[i].cmd == c) return g_cmdb[i].label;
    return NULL;
}

/* ---- setting them up ---- */

static void cmd_keys_run(Thread *t)
{
    wchar_t p[MAX_PATH];
    keys_path(p, 0);
    if (GetFileAttributesW(p) == INVALID_FILE_ATTRIBUTES) {   /* a template: every action, as it is now */
        size_t cap = 4096, len = 0;
        char *tpl = malloc(cap);
        len = (size_t)snprintf(tpl, cap, "{\n");
        for (int a = 0; a < NACT; a++) len += (size_t)snprintf(tpl + len, cap - len, "  \"%s\": \"%s\",\n", k_act[a].name, k_act[a].def);
        len += (size_t)snprintf(tpl + len, cap - len, "  \"command:Explain the last turn's changes\": \"Ctrl+Shift+E\"\n}\n");
        char *p8 = wide_to_utf8(p);
        if (p8) pl_write_file(p8, tpl, len);
        free(p8);
        free(tpl);
    }
    editor_open(t, p, 2);
    wcscpy(g_flash, L"Change a key, or bind any command (\"command:<its name>\"); saved, they apply when c3code starts next");
    g_flash_tick = GetTickCount();
}
CMD(k_cmd_keys, 96, L"Keys\x2026", L"rebind them, or give any command a key (keys.json, shared with c3 tui)", NULL, NULL, NULL, NULL, cmd_keys_run)
