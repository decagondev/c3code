#include "app/c3.h"

/* this file's own functions */
static char *recipe_task_lookup(const char *name, void *ctx);
static void cmd_recipes_edit_run(Thread *t);

/* c3code: work/recipes.c. Part of the single translation unit built from src/main.c (see ARCHITECTURE.md). */

/* ---------- recipes: a whole workflow, saved and run in one go (recipes.md) ---------- */



void recipes_path(wchar_t *out) { _snwprintf(out, MAX_PATH - 1, L"%ls\\recipes.md", g_data_dir); out[MAX_PATH - 1] = 0; }

void recipes_load(void)   /* recipes.md, parsed by work/recipe_parse */
{
    recipe_free(g_recipes, g_nrecipes);
    g_nrecipes = 0;
    wchar_t path[MAX_PATH];
    recipes_path(path);
    if (GetFileAttributesW(path) == INVALID_FILE_ATTRIBUTES) write_text_file(path, recipe_defaults);
    char *src = read_file(path, NULL);
    if (!src) return;
    g_nrecipes = recipe_parse(src, g_recipes, 40);
    free(src);
}

static char *recipe_task_lookup(const char *name, void *ctx) { return !strcmp(name, "task") ? xstrdup(ctx ? (const char *)ctx : "") : NULL; }

void recipe_run(int i, Thread *base)   /* asks for {{task}} if the recipe has one */
{
    if (i < 0 || i >= g_nrecipes || !base) return;
    Recipe *r = &g_recipes[i];
    wchar_t task[2000] = L"";
    if (strstr(r->prompt, "{{task}}")) {
        wchar_t title[140], *wn = utf8_to_wide(r->name);
        _snwprintf(title, 139, L"%ls", wn ? wn : L"Recipe");
        title[139] = 0;
        free(wn);
        g_prompt_ok_label = L"Run";
        BOOL ok = prompt_text(title, L"What should it do?", task, 2000);
        g_prompt_ok_label = NULL;
        if (!ok || !task[0]) return;
    }
    char *t8 = wide_to_utf8(task);
    recipe_run_with(i, base, t8);
    free(t8);
}

void recipe_run_with(int i, Thread *base, const char *task_utf8)   /* the task given (the remote page asks for it there) */
{
    if (i < 0 || i >= g_nrecipes || !base) return;
    Recipe *r = &g_recipes[i];
    char *ut = xstrdup(task_utf8 ? task_utf8 : "");
    char *withtask = ph_expand(r->prompt, recipe_task_lookup, ut);   /* {{task}} first (core/placeholders), then the usual ones */
    char *prompt = expand_placeholders(base, withtask);
    free(withtask);
    int prov = base->provider;
    static const char *names[PROV_COUNT] = { "claude", "codex", "grok", "opencode", "cursor", "gemini", "qwen", "goose", "copilot" };
    for (int pv = 0; pv < PROV_COUNT; pv++) if (!_stricmp(r->agent, names[pv])) prov = pv;
    const wchar_t *folder = base->wt_main[0] ? WT(base->wt_main) : WT(base->folder);
    wchar_t name[96];
    char nm[96];
    first_line(ut && *ut ? ut : r->name, nm, sizeof nm, 50);
    utf8_to_wbuf(nm, name, 96);
    int kind = !_stricmp(r->loop, "ralph") ? LK_RALPH : !_stricmp(r->loop, "uper") ? LK_UPER : !_stricmp(r->loop, "qa") ? LK_QA :
               !_stricmp(r->loop, "custom") ? LK_CUSTOM : -1;
    if (kind >= 0) {
        Loop *L = loop_start(kind, folder, prov, prompt, r->check, 20, 3, kind == LK_RALPH, r->worktree && base->git_repo, name);
        Thread *t = L ? thread_by_id(L->tid) : NULL;
        if (t && r->model[0]) { snprintf(t->model_sel, sizeof t->model_sel, "%s", r->model); }
        loop_board_open();
    } else {
        Thread *t = r->worktree && base->git_repo ? worktree_thread(folder, prov, name, TRUE) : NULL;
        if (!t) { t = thread_new(folder, 0, prov); if (t) { folder_defaults_apply(t); t->provider = prov; tab_open(t); thread_select(t); } }
        if (t) {
            if (r->model[0]) snprintf(t->model_sel, sizeof t->model_sel, "%s", r->model);
            if (!_stricmp(r->mode, "read-only")) {
                if (prov == PROV_CLAUDE || prov == PROV_CODEX) t->mode = 2;
                else for (int k = 0; k < g_acp[prov].nmodes; k++)
                    if (!strcmp(g_acp[prov].modes[k].id, "plan") || !strcmp(g_acp[prov].modes[k].id, "ask")) { snprintf(t->acp_mode, sizeof t->acp_mode, "%s", g_acp[prov].modes[k].id); break; }
            }
            send_text(t, prompt, NULL, NULL);
            wset(t->title, sizeof t->title, name);
            invalidate_chrome();
        }
    }
    free(prompt);
    free(ut);
}

/* ---- its commands in the palette (ui/commands.h) ---- */

static void cmd_recipes_edit_run(Thread *t) { (void)t; { wchar_t rp[MAX_PATH]; recipes_load(); recipes_path(rp); ShellExecuteW(g_hwnd, L"open", rp, NULL, NULL, SW_SHOWNORMAL); } }
CMD(k_cmd_recipes_edit, 49, L"Edit recipes", L"recipes.md: workflows you run in one go", NULL, NULL, NULL, NULL, cmd_recipes_edit_run)
