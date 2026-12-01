#include "app/c3.h"

/* this file's own functions */
static char *folder_key(const wchar_t *folder);
static void browse_folder(void);
static void provider_label(const char *key, size_t n, wchar_t *out, int cap);
static void model_line(const AcpChoice *m, size_t skip, wchar_t *out, int cap);
static void add_model_items(HMENU m, const AcpCatalog *c, const Thread *t, const char *prefix, size_t plen, BOOL *any_checked);
static int acp_model_search(const AcpCatalog *c, const Thread *t, POINT pt);
static void show_acp_mode_menu(Thread *t);

/* c3code: core/folders.c. Part of the single translation unit built from src/main.c (see ARCHITECTURE.md). */

/* ---------- recent folders and per-folder defaults ---------- */

void recent_add(const wchar_t *folder)
{
    if (!folder || !folder[0]) return;
    int at = -1;
    for (int i = 0; i < g_nrecent; i++) if (!_wcsicmp(g_recent[i], folder)) { at = i; break; }
    if (at < 0) at = g_nrecent < 10 ? g_nrecent++ : 9;
    for (int i = at; i > 0; i--) wcscpy(g_recent[i], g_recent[i - 1]);
    wcsncpy(g_recent[0], folder, MAX_PATH - 1);
    g_recent[0][MAX_PATH - 1] = 0;
}

static char *folder_key(const wchar_t *folder)
{
    wchar_t k[MAX_PATH];
    wcsncpy(k, folder, MAX_PATH - 1);
    k[MAX_PATH - 1] = 0;
    size_t n = wcslen(k);
    while (n > 3 && (k[n - 1] == L'\\' || k[n - 1] == L'/')) k[--n] = 0;
    CharLowerW(k);
    return wide_to_utf8(k);
}

/* Remember how this folder was last used (called when a message is sent). */
void folder_defaults_record(Thread *t)
{
    char *key = folder_key(WT(t->folder));
    if (!key) return;
    if (!g_folder_defs) g_folder_defs = cJSON_CreateObject();
    cJSON *o = cJSON_CreateObject();
    cJSON_AddNumberToObject(o, "provider", t->provider);
    cJSON_AddNumberToObject(o, "mode", t->mode);
    cJSON_AddStringToObject(o, "model", t->model_sel);
    cJSON_AddStringToObject(o, "effort", t->effort_sel);
    cJSON_AddStringToObject(o, "cyber", t->cyber_sel);
    cJSON_AddStringToObject(o, "acp_mode", t->acp_mode);
    cJSON_DeleteItemFromObjectCaseSensitive(g_folder_defs, key);
    cJSON_AddItemToObject(g_folder_defs, key, o);
    free(key);
}

/* A fresh thread pointed at a folder: start the way you last used that folder. */
BOOL folder_defaults_apply(Thread *t)
{
    if (!t || t->has_messages || t->session.agent.running || !g_folder_defs) return FALSE;
    char *key = folder_key(WT(t->folder));
    const cJSON *o = key ? cJSON_GetObjectItemCaseSensitive(g_folder_defs, key) : NULL;
    free(key);
    if (!o) return FALSE;
    const cJSON *pv = cJSON_GetObjectItemCaseSensitive(o, "provider"), *mv = cJSON_GetObjectItemCaseSensitive(o, "mode");
    if (cJSON_IsNumber(pv) && pv->valueint >= 0 && pv->valueint < PROV_COUNT) t->provider = pv->valueint;
    if (cJSON_IsNumber(mv) && mv->valueint >= 0 && mv->valueint < mode_count(t->provider)) t->mode = mv->valueint;
    snprintf(t->model_sel, sizeof t->model_sel, "%s", jstr(o, "model") ? jstr(o, "model") : "");
    snprintf(t->effort_sel, sizeof t->effort_sel, "%s", jstr(o, "effort") ? jstr(o, "effort") : "");
    snprintf(t->cyber_sel, sizeof t->cyber_sel, "%s", jstr(o, "cyber") ? jstr(o, "cyber") : "");
    snprintf(t->acp_mode, sizeof t->acp_mode, "%s", jstr(o, "acp_mode") ? jstr(o, "acp_mode") : "");
    return TRUE;
}

void set_thread_folder(Thread *t, const wchar_t *folder)   /* from Browse or the recent list */
{
    SetWindowTextW(g_folder, folder);   /* EN_CHANGE copies it into the thread */
    wset(t->folder, sizeof t->folder, folder);
    if (folder_defaults_apply(t)) {
        wcscpy(g_flash, L"Using this folder's last settings");
        g_flash_tick = GetTickCount();
    }
    t->git_repo = FALSE;
    git_refresh(t, TRUE);
    update_controls();
    layout();
    invalidate_chrome();
    save_index();
}

static void browse_folder(void)
{
    BROWSEINFOW bi = { 0 };
    bi.hwndOwner = g_hwnd;
    bi.lpszTitle = L"Choose the project folder Claude should work in";
    bi.ulFlags = BIF_RETURNONLYFSDIRS | BIF_NEWDIALOGSTYLE;
    PIDLIST_ABSOLUTE pidl = SHBrowseForFolderW(&bi);
    if (pidl) {
        wchar_t path[MAX_PATH];
        if (SHGetPathFromIDListW(pidl, path) && g_cur) set_thread_folder(g_cur, path);
        CoTaskMemFree(pidl);
    }
}

/* "Browse…": recent folders first, then the folder picker. */
void show_browse_menu(void)
{
    if (!g_cur) return;
    int n = 0;
    for (int i = 0; i < g_nrecent; i++) if (GetFileAttributesW(g_recent[i]) != INVALID_FILE_ATTRIBUTES) n++;
    if (!n) { browse_folder(); return; }
    HMENU m = CreatePopupMenu();
    AppendMenuW(m, MF_STRING | MF_GRAYED, 0, L"RECENT FOLDERS");
    for (int i = 0; i < g_nrecent; i++) {
        if (GetFileAttributesW(g_recent[i]) == INVALID_FILE_ATTRIBUTES) continue;   /* gone: don't offer it */
        wchar_t line[MAX_PATH + 80];
        _snwprintf(line, MAX_PATH + 79, L"%ls\t%ls", path_basename(g_recent[i]), g_recent[i]);
        line[MAX_PATH + 79] = 0;
        AppendMenuW(m, MF_STRING | (!_wcsicmp(g_recent[i], WT(g_cur->folder)) ? MF_CHECKED : 0), 8000 + i, line);
    }
    AppendMenuW(m, MF_SEPARATOR, 0, NULL);
    AppendMenuW(m, MF_STRING, 7999, L"Browse\x2026");
    RECT r;
    GetWindowRect(g_browse, &r);
    int cmd = TrackPopupMenu(m, TPM_RETURNCMD | TPM_LEFTALIGN | TPM_TOPALIGN | TPM_NONOTIFY, r.left, r.bottom + S(4), 0, g_hwnd, NULL);
    DestroyMenu(m);
    if (cmd == 7999) browse_folder();
    else if (cmd >= 8000 && cmd < 8010) {
        wchar_t pick[MAX_PATH];
        wcscpy(pick, g_recent[cmd - 8000]);
        set_thread_folder(g_cur, pick);
    }
}


const char *stristr_a(const char *hay, const char *needle)
{
    size_t n = strlen(needle);
    if (!n) return hay;
    for (; *hay; hay++) if (!_strnicmp(hay, needle, n)) return hay;
    return NULL;
}

/* "groq" -> "Groq", "openrouter" -> "OpenRouter"; others get a capital first letter. */
static void provider_label(const char *key, size_t n, wchar_t *out, int cap)
{
    static const struct { const char *k, *name; } known[] = {
        { "openrouter", "OpenRouter" }, { "groq", "Groq" }, { "ollama", "Ollama" }, { "ollama-cloud", "Ollama Cloud" },
        { "openai", "OpenAI" }, { "anthropic", "Anthropic" }, { "google", "Google" }, { "xai", "xAI" }, { "x-ai", "xAI" },
        { "deepseek", "DeepSeek" }, { "mistral", "Mistral" }, { "mistralai", "Mistral" }, { "meta-llama", "Meta Llama" },
        { "lmstudio", "LM Studio" }, { "opencode", "OpenCode Zen" }, { "github-copilot", "GitHub Copilot" },
        { "amazon-bedrock", "Amazon Bedrock" }, { "azure", "Azure" }, { "cerebras", "Cerebras" }, { "qwen", "Qwen" },
        { "moonshotai", "Moonshot AI" }, { "z-ai", "Z.ai" }, { "nvidia", "NVIDIA" }, { "cohere", "Cohere" },
    };
    char k[64];
    if (n >= sizeof k) n = sizeof k - 1;
    memcpy(k, key, n);
    k[n] = 0;
    for (size_t i = 0; i < sizeof known / sizeof known[0]; i++)
        if (!_stricmp(k, known[i].k)) { utf8_to_wbuf(known[i].name, out, cap); return; }
    if (k[0] >= 'a' && k[0] <= 'z') k[0] = (char)(k[0] - 32);
    utf8_to_wbuf(k, out, cap);
}

/* A model's menu line: its name without the group prefix(es), then the description. */
static void model_line(const AcpChoice *m, size_t skip, wchar_t *out, int cap)
{
    const char *nm = m->name;
    /* names often repeat the id ("groq/llama-3.3"): drop the part the submenus already say */
    if (skip && !strncmp(nm, m->id, skip)) nm += skip;
    else if (skip >= 2) {   /* or just the innermost group ("anthropic/claude-..." under OpenRouter > Anthropic) */
        const char *end = m->id + skip - 1, *seg = end;   /* the prefix ends with '/' */
        while (seg > m->id && seg[-1] != '/') seg--;
        size_t sl = (size_t)(end - seg);
        if (sl && !strncmp(nm, seg, sl) && nm[sl] == '/') nm += sl + 1;
    }
    wchar_t wn[100], wd[120];
    utf8_to_wbuf(nm, wn, 100);
    utf8_to_wbuf(m->desc, wd, 120);
    if (wcslen(wd) > 50) wcscpy(wd + 47, L"\x2026");
    _snwprintf(out, cap - 1, wd[0] ? L"%ls\t%ls" : L"%ls", wn, wd);
    out[cap - 1] = 0;
}

/* Models whose ids start with prefix[0..plen), grouped by the next path segment when there are many
 * (OpenRouter's "openrouter/anthropic/claude-..."); a model is in the group if its id has a '/'. */
static void add_model_items(HMENU m, const AcpCatalog *c, const Thread *t, const char *prefix, size_t plen, BOOL *any_checked)
{
    int count = 0;
    for (int i = 0; i < c->nmodels; i++) if (!strncmp(c->models[i].id, prefix, plen)) count++;
    BOOL nest = count > 25;   /* a big group splits again by the next segment */
    char seen[64][48];
    int nseen = 0;
    for (int i = 0; i < c->nmodels; i++) {
        const AcpChoice *mc = &c->models[i];
        if (strncmp(mc->id, prefix, plen)) continue;
        const char *rest = mc->id + plen, *slash = strchr(rest, '/');
        if (nest && slash && slash - rest < 47) {
            size_t sl = (size_t)(slash - rest);
            BOOL done = FALSE;
            for (int k = 0; k < nseen; k++) if (strlen(seen[k]) == sl && !strncmp(seen[k], rest, sl)) done = TRUE;
            if (done) continue;
            if (nseen < 64) { memcpy(seen[nseen], rest, sl); seen[nseen][sl] = 0; nseen++; }
            char sub_prefix[160];
            snprintf(sub_prefix, sizeof sub_prefix, "%.*s%.*s/", (int)plen, prefix, (int)sl, rest);
            HMENU sub = CreatePopupMenu();
            BOOL sub_checked = FALSE;
            add_model_items(sub, c, t, sub_prefix, strlen(sub_prefix), &sub_checked);
            wchar_t lab[80];
            provider_label(rest, sl, lab, 80);
            AppendMenuW(m, MF_POPUP | (sub_checked ? MF_CHECKED : 0), (UINT_PTR)sub, lab);
            if (sub_checked) *any_checked = TRUE;
            continue;
        }
        wchar_t line[260];
        model_line(mc, plen, line, 260);
        BOOL on = !strcmp(t->model_sel, mc->id);
        if (on) *any_checked = TRUE;
        AppendMenuW(m, MF_STRING | (on ? MF_CHECKED : 0), IDM_ACP_MODEL + i, line);
    }
}

/* "Search models...": type part of a name, pick from the matches. Returns a model index or -1. */
static int acp_model_search(const AcpCatalog *c, const Thread *t, POINT pt)
{
    wchar_t q[96] = L"";
    g_prompt_ok_label = L"Search";
    BOOL ok_q = prompt_text(L"Search models", L"Part of a model's name or id (e.g. \"sonnet\", \"llama 70b\", \"groq\"):", q, 96);
    g_prompt_ok_label = NULL;
    if (!ok_q || !q[0]) return -1;
    char qu[200];
    WideCharToMultiByte(CP_UTF8, 0, q, -1, qu, sizeof qu, NULL, NULL);
    char *words[8];
    int nw = 0;   /* every word must match, in any order */
    for (char *w = strtok(qu, " "); w && nw < 8; w = strtok(NULL, " ")) words[nw++] = w;
    HMENU m = CreatePopupMenu();
    int shown = 0;
    for (int i = 0; i < c->nmodels && shown < 60; i++) {
        BOOL ok = TRUE;
        for (int k = 0; k < nw && ok; k++)
            if (!stristr_a(c->models[i].id, words[k]) && !stristr_a(c->models[i].name, words[k])) ok = FALSE;
        if (!ok) continue;
        wchar_t line[260], wid[100];
        model_line(&c->models[i], 0, line, 200);
        utf8_to_wbuf(c->models[i].id, wid, 100);
        size_t L = wcslen(line);
        if (!wcschr(line, L'\t')) _snwprintf(line + L, 259 - L, L"\t%ls", wid);   /* show the id when there's no description */
        line[259] = 0;
        AppendMenuW(m, MF_STRING | (!strcmp(t->model_sel, c->models[i].id) ? MF_CHECKED : 0), IDM_ACP_MODEL + i, line);
        shown++;
    }
    if (!shown) AppendMenuW(m, MF_STRING | MF_GRAYED, 0, L"No models match");
    SetForegroundWindow(g_hwnd);   /* the dialog just closed: a popup menu needs its owner in front */
    int cmd = TrackPopupMenu(m, TPM_RETURNCMD | TPM_LEFTALIGN | TPM_TOPALIGN | TPM_NONOTIFY, pt.x, pt.y, 0, g_hwnd, NULL);
    DestroyMenu(m);
    return cmd >= IDM_ACP_MODEL && cmd < IDM_ACP_MODEL + c->nmodels ? cmd - IDM_ACP_MODEL : -1;
}

/* ACP agents: models and reasoning levels exactly as the agent offers them, grouped by provider. */
void show_acp_model_menu(Thread *t)
{
    AcpCatalog *c = &g_acp[t->provider];
    HMENU m = CreatePopupMenu();
    wchar_t line[400], nm[100], ds[160];
    AppendMenuW(m, MF_STRING | MF_GRAYED, 0, L"MODEL");
    if (c->nmodels > 12) AppendMenuW(m, MF_STRING, IDM_ACP_SEARCH, L"Search models\x2026");
    AppendMenuW(m, MF_STRING | (!t->model_sel[0] ? MF_CHECKED : 0), IDM_ACP_MODEL - 1, L"Agent default");
    if (!c->nmodels) AppendMenuW(m, MF_STRING | MF_GRAYED, 0, L"(the list loads when a session starts)");
    /* group by the provider part of "provider/model" when there's more than one provider */
    char groups[48][48];
    int ngroups = 0, ungrouped = 0;
    for (int i = 0; i < c->nmodels; i++) {
        const char *sl = strchr(c->models[i].id, '/');
        if (!sl || sl - c->models[i].id >= 47) { ungrouped++; continue; }
        size_t gl = (size_t)(sl - c->models[i].id);
        BOOL have = FALSE;
        for (int g = 0; g < ngroups; g++) if (strlen(groups[g]) == gl && !strncmp(groups[g], c->models[i].id, gl)) have = TRUE;
        if (!have && ngroups < 48) { memcpy(groups[ngroups], c->models[i].id, gl); groups[ngroups][gl] = 0; ngroups++; }
    }
    BOOL grouped = ngroups >= 2 || (ngroups == 1 && c->nmodels > 25);
    if (!grouped) {
        BOOL dummy = FALSE;
        add_model_items(m, c, t, "", 0, &dummy);
    } else {
        for (int g = 0; g < ngroups; g++) {
            char pre[64];
            snprintf(pre, sizeof pre, "%s/", groups[g]);
            HMENU sub = CreatePopupMenu();
            BOOL checked = FALSE;
            add_model_items(sub, c, t, pre, strlen(pre), &checked);
            int n = 0;   /* models in the group (not submenu entries) */
            for (int i = 0; i < c->nmodels; i++) if (!strncmp(c->models[i].id, pre, strlen(pre))) n++;
            wchar_t lab[80], full[100];
            provider_label(groups[g], strlen(groups[g]), lab, 80);
            _snwprintf(full, 99, L"%ls\t%d", lab, n);   /* "OpenRouter     312" */
            full[99] = 0;
            AppendMenuW(m, MF_POPUP | (checked ? MF_CHECKED : 0), (UINT_PTR)sub, full);
        }
        if (ungrouped) {   /* models without a provider prefix stay at the top level */
            AppendMenuW(m, MF_SEPARATOR, 0, NULL);
            for (int i = 0; i < c->nmodels; i++) {
                const char *sl = strchr(c->models[i].id, '/');
                if (sl && sl - c->models[i].id < 47) continue;
                model_line(&c->models[i], 0, line, 400);
                AppendMenuW(m, MF_STRING | (!strcmp(t->model_sel, c->models[i].id) ? MF_CHECKED : 0), IDM_ACP_MODEL + i, line);
            }
        }
    }
    if (c->nthoughts) {
        AppendMenuW(m, MF_SEPARATOR, 0, NULL);
        AppendMenuW(m, MF_STRING | MF_GRAYED, 0, L"REASONING");
        AppendMenuW(m, MF_STRING | (!t->effort_sel[0] ? MF_CHECKED : 0), IDM_ACP_EFFORT, L"Agent default");
        for (int i = 0; i < c->nthoughts; i++) {
            utf8_to_wbuf(c->thoughts[i].name, nm, 100);
            utf8_to_wbuf(c->thoughts[i].desc, ds, 160);
            _snwprintf(line, 399, ds[0] ? L"%ls\t%ls" : L"%ls", nm, ds);
            line[399] = 0;
            AppendMenuW(m, MF_STRING | (!strcmp(t->effort_sel, c->thoughts[i].id) ? MF_CHECKED : 0), IDM_ACP_EFFORT + 1 + i, line);
        }
    }
    RECT r;
    GetWindowRect(g_model, &r);
    POINT at = { r.left, r.bottom + S(4) };
    int cmd = TrackPopupMenu(m, TPM_RETURNCMD | TPM_LEFTALIGN | TPM_TOPALIGN | TPM_NONOTIFY, at.x, at.y, 0, g_hwnd, NULL);
    DestroyMenu(m);   /* destroys the submenus too */
    char bm[96], be[24];
    strcpy(bm, t->model_sel);
    strcpy(be, t->effort_sel);
    if (cmd == IDM_ACP_SEARCH) {
        int i = acp_model_search(c, t, at);
        if (i >= 0) snprintf(t->model_sel, sizeof t->model_sel, "%s", c->models[i].id);
    } else if (cmd == IDM_ACP_MODEL - 1) {
        t->model_sel[0] = 0;
    } else if (cmd >= IDM_ACP_MODEL && cmd < IDM_ACP_MODEL + c->nmodels) {
        snprintf(t->model_sel, sizeof t->model_sel, "%s", c->models[cmd - IDM_ACP_MODEL].id);
    } else if (cmd >= IDM_ACP_EFFORT && cmd <= IDM_ACP_EFFORT + c->nthoughts) {
        int i = cmd - IDM_ACP_EFFORT;
        if (i == 0) t->effort_sel[0] = 0;
        else snprintf(t->effort_sel, sizeof t->effort_sel, "%s", c->thoughts[i - 1].id);
    }
    if (strcmp(bm, t->model_sel) || strcmp(be, t->effort_sel)) model_changed(t);
}

static void show_acp_mode_menu(Thread *t)
{
    AcpCatalog *c = &g_acp[t->provider];
    HMENU m = CreatePopupMenu();
    wchar_t line[300], nm[100], ds[160];
    AppendMenuW(m, MF_STRING | (!t->acp_mode[0] ? MF_CHECKED : 0), IDM_MODE_BASE, L"Agent default");
    if (!c->nmodes) AppendMenuW(m, MF_STRING | MF_GRAYED, 0, L"(modes load when a session starts)");
    for (int i = 0; i < c->nmodes; i++) {
        utf8_to_wbuf(c->modes[i].name, nm, 100);
        utf8_to_wbuf(c->modes[i].desc, ds, 160);
        if (wcslen(ds) > 60) wcscpy(ds + 57, L"\x2026");
        _snwprintf(line, 299, ds[0] ? L"%ls\t%ls" : L"%ls", nm, ds);
        line[299] = 0;
        AppendMenuW(m, MF_STRING | (!strcmp(t->acp_mode, c->modes[i].id) ? MF_CHECKED : 0), IDM_MODE_BASE + 1 + i, line);
    }
    RECT r;
    GetWindowRect(g_mode, &r);
    int cmd = TrackPopupMenu(m, TPM_RETURNCMD | TPM_LEFTALIGN | TPM_TOPALIGN | TPM_NONOTIFY, r.left, r.bottom + S(4), 0, g_hwnd, NULL);
    DestroyMenu(m);
    if (cmd < IDM_MODE_BASE || cmd > IDM_MODE_BASE + c->nmodes) return;
    int i = cmd - IDM_MODE_BASE;
    if (i == 0) t->acp_mode[0] = 0;
    else snprintf(t->acp_mode, sizeof t->acp_mode, "%s", c->modes[i - 1].id);
    acp_apply_choices(t);   /* takes effect right away in a live session */
    save_index();
    update_controls();
}

void (*g_mode_switch)(Thread *t);

void show_mode_menu(void)
{
    if (!g_cur) return;
    if (IS_ACP(g_cur->provider)) { show_acp_mode_menu(g_cur); return; }
    HMENU m = CreatePopupMenu();
    for (int i = 0; i < mode_count(g_cur->provider); i++)
        AppendMenuW(m, MF_STRING | (i == g_cur->mode ? MF_CHECKED : 0), IDM_MODE_BASE + i, mode_desc(g_cur->provider, i));
    RECT r;
    GetWindowRect(g_mode, &r);
    int cmd = TrackPopupMenu(m, TPM_RETURNCMD | TPM_LEFTALIGN | TPM_TOPALIGN | TPM_NONOTIFY,
                             r.left, r.bottom + S(4), 0, g_hwnd, NULL);
    DestroyMenu(m);
    if (cmd >= IDM_MODE_BASE && cmd < IDM_MODE_BASE + mode_count(g_cur->provider)) {
        int nm = cmd - IDM_MODE_BASE;
        if (g_cur->provider == PROV_CODEX && nm == 4 && g_cur->mode != 4) g_cur->mode_before_plan = g_cur->mode + 1;   /* Codex's Plan mode (roadmap 80): where to go back to */
        g_cur->mode = nm;
        save_index();
        update_controls();
        if (g_mode_switch) g_mode_switch(g_cur);   /* a running session switches in place (ui/model_menus.c: roadmap 57) */
    }
}

void show_provider_menu(void)
{
    if (!g_cur) return;
    HMENU m = CreatePopupMenu();
    for (int p = 0; p < PROV_COUNT; p++) {
        if (p == PROV_GROK) AppendMenuW(m, MF_SEPARATOR, 0, NULL);   /* the ACP agents */
        AppendMenuW(m, MF_STRING | (g_cur->provider == p ? MF_CHECKED : 0), IDM_PROV_BASE + p, WT(k_prov_menu[p]));
    }
    RECT r;
    GetWindowRect(g_prov, &r);
    int cmd = TrackPopupMenu(m, TPM_RETURNCMD | TPM_LEFTALIGN | TPM_TOPALIGN | TPM_NONOTIFY,
                             r.left, r.bottom + S(4), 0, g_hwnd, NULL);
    DestroyMenu(m);
    if (cmd >= IDM_PROV_BASE && cmd < IDM_PROV_BASE + PROV_COUNT) set_provider(g_cur, cmd - IDM_PROV_BASE);
}

void set_provider(Thread *t, int pv)   /* before a session starts: switch the thread's agent */
{
    if (!t || pv == t->provider || t->session.agent.running || pv < 0 || pv >= PROV_COUNT) return;
    t->provider = pv;
    t->mode = 0;
    t->model_sel[0] = t->effort_sel[0] = t->cyber_sel[0] = t->acp_mode[0] = 0;
    t->session.id[0] = 0;
    t->model[0] = 0;
    save_index();
    update_controls();
    invalidate_chrome();
}
