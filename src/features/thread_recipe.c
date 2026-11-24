/* c3code: features/thread_recipe.c. Save a finished thread as a recipe: its agent, model, mode and worktree, and the
 * messages that drove it as the steps, under {{task}}. It's appended to recipes.md, which opens in the editor at the
 * new recipe: turning one conversation into a template is yours to finish. */
#include "app/c3.h"

static const char *k_recipe_agent[PROV_COUNT] = { "claude", "codex", "grok", "opencode", "cursor", "gemini", "qwen", "goose", "copilot" };

static void thread_to_recipe(Thread *t)
{
    if (!t || !t->has_messages) return;
    wchar_t name[120];
    wcsncpy(name, WT(t->title), 119);
    name[119] = 0;
    g_prompt_ok_label = L"Save the recipe";
    BOOL ok = prompt_text(L"Save this thread as a recipe", L"Its name in Ctrl+K (\"Recipe: ...\"). You can finish the wording in the editor next.", name, 120);
    g_prompt_ok_label = NULL;
    if (!ok || !name[0]) return;
    for (wchar_t *c = name; *c; c++) if (*c == L'\n' || *c == L'\r' || *c == L'#') *c = L' ';
    char *n8 = wide_to_utf8(name);
    char final_name[200];
    u8_set(final_name, sizeof final_name, n8 ? n8 : "Recipe");
    free(n8);
    recipes_load();
    for (int dup = 2; dup < 50; dup++) {   /* a name that isn't taken */
        BOOL taken = FALSE;
        for (int i = 0; i < g_nrecipes; i++) if (!_stricmp(g_recipes[i].name, final_name)) taken = TRUE;
        if (!taken) break;
        char base[180];
        u8_set(base, sizeof base, final_name);
        char *paren = strstr(base, " (");
        if (paren) *paren = 0;
        snprintf(final_name, sizeof final_name, "%s (%d)", base, dup);
    }
    /* the messages that drove it */
    int n = 0;
    char *storage = NULL, **v = log_lines(t, &n, &storage);
    size_t cap = 4096, len = 0;
    char *steps = malloc(cap);
    steps[0] = 0;
    int k = 0;
    for (int i = 0; i < n && k < 8; i++) {
        cJSON *j = cJSON_Parse(v[i]);
        const char *c3 = j ? jstr(j, "c3") : NULL, *text = j ? jstr(j, "text") : NULL;
        if (c3 && !strcmp(c3, "user") && text && *text) {
            char one[700];
            u8_set(one, sizeof one, text);
            for (char *c = one; *c; c++) if (*c == '\n' || *c == '\r') *c = ' ';   /* one line each */
            size_t need = len + strlen(one) + 16;
            if (need > cap) { cap = need * 2; steps = realloc(steps, cap); }
            len += (size_t)snprintf(steps + len, cap - len, "%d. %s\n", ++k, one);
        }
        cJSON_Delete(j);
    }
    free(v);
    free(storage);
    if (!k) { free(steps); wcscpy(g_flash, L"Nothing to save: this thread has no messages of yours"); g_flash_tick = GetTickCount(); return; }
    size_t rcap = len + 1200;
    char *rec = malloc(rcap);
    size_t rl = (size_t)snprintf(rec, rcap, "\n## %s\nagent: %s\n", final_name, k_recipe_agent[t->provider]);
    if (t->model_sel[0]) rl += (size_t)snprintf(rec + rl, rcap - rl, "model: %s\n", t->model_sel);
    if (t->mode == 2) rl += (size_t)snprintf(rec + rl, rcap - rl, "mode: read-only\n");
    if (t->wt_main[0]) rl += (size_t)snprintf(rec + rl, rcap - rl, "worktree: yes\n");
    snprintf(rec + rl, rcap - rl, "---\n{{task}}\n\nWork through it the way an earlier thread did (\"%.100s\"):\n%s", t->title, steps);
    free(steps);
    /* append it, then show it */
    wchar_t path[MAX_PATH];
    recipes_path(path);
    size_t old_len = 0;
    char *old = read_file(path, &old_len);
    if (!old) { old = xstrdup(recipe_defaults); old_len = strlen(old); }
    int line = 1;
    for (size_t i = 0; i < old_len; i++) line += old[i] == '\n';
    size_t total = old_len + strlen(rec) + 2;
    char *all = malloc(total);
    snprintf(all, total, "%s%s%s", old, old_len && old[old_len - 1] != '\n' ? "\n" : "", rec);
    free(old);
    char *p8 = wide_to_utf8(path);
    BOOL saved = p8 && pl_write_file(p8, all, strlen(all));
    free(p8);
    free(all);
    free(rec);
    if (!saved) { MessageBoxW(g_hwnd, L"Couldn't write recipes.md.", APP_TITLE, MB_ICONWARNING | MB_OK); return; }
    recipes_load();
    wchar_t msg[200];
    _snwprintf(msg, 199, L"Saved as the recipe \x201C%ls\x201D: Ctrl+K > Recipe: %ls", WT(final_name), WT(final_name));
    msg[199] = 0;
    wcscpy(g_flash, msg);
    g_flash_tick = GetTickCount();
    InvalidateRect(g_hwnd, &g_rc_status, FALSE);
    editor_open(t, path, line + 1);   /* at the new recipe, to finish its wording */
}

/* ---- its command ---- */

static BOOL cmd_to_recipe_when(Thread *t) { return t && t->has_messages && !t->scratch_for; }
static void cmd_to_recipe_run(Thread *t) { thread_to_recipe(t); }
CMD(k_cmd_to_recipe, 58, L"Save this thread as a recipe\x2026", L"its agent, model and mode; your messages as the steps, under {{task}}", NULL, NULL, NULL, cmd_to_recipe_when, cmd_to_recipe_run)
