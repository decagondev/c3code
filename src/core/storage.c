#include "app/c3.h"

/* c3code: core/storage.c. Part of the single translation unit built from src/main.c (see ARCHITECTURE.md). */

/* ---------- storage: %APPDATA%\c3code\index.json + threads\<uid>.jsonl ---------- */

void storage_init(void)
{
    wchar_t base[MAX_PATH], sub[MAX_PATH];
    DWORD own = GetEnvironmentVariableW(L"C3CODE_DATA_DIR", g_data_dir, MAX_PATH);   /* a data folder of its own for this run (roadmap 35: a check beside your own c3code) */
    if (own && own < MAX_PATH) {
        size_t n = wcslen(g_data_dir);
        while (n > 3 && (g_data_dir[n - 1] == L'\\' || g_data_dir[n - 1] == L'/')) g_data_dir[--n] = 0;
    } else {
        if (FAILED(SHGetFolderPathW(NULL, CSIDL_APPDATA, NULL, 0, base))) GetCurrentDirectoryW(MAX_PATH, base);
        _snwprintf(g_data_dir, MAX_PATH - 1, L"%ls\\c3code", base);
    }
    CreateDirectoryW(g_data_dir, NULL);
    _snwprintf(sub, MAX_PATH - 1, L"%ls\\threads", g_data_dir);
    CreateDirectoryW(sub, NULL);
}

void thread_log_path(const Thread *t, wchar_t *out)
{
    wchar_t *u = utf8_to_wide(t->uid);
    _snwprintf(out, MAX_PATH - 1, L"%ls\\threads\\%ls.jsonl", g_data_dir, u ? u : L"x");
    out[MAX_PATH - 1] = 0;
    free(u);
}

void thread_log_append(Thread *t, const char *line)
{
    if (!t->log) {
        wchar_t path[MAX_PATH];
        thread_log_path(t, path);
        t->log = _wfopen(path, L"ab");
        if (!t->log) return;
    }
    if (line[0] == '{' && strncmp(line, "{\"c3ts\"", 7)) {   /* every event gets the time it happened */
        fprintf(t->log, "{\"c3ts\":%lld%s", now_unix(), line[1] == '}' ? "" : ",");
        fputs(line + 1, t->log);
    } else fputs(line, t->log);
    fputc('\n', t->log);
    t->nevents++;
    fflush(t->log);
}

void save_index(void)
{
    if (g_loading) return;
    cJSON *root = cJSON_CreateObject();
    if (g_cur) cJSON_AddStringToObject(root, "current", g_cur->uid);
    cJSON *st = cJSON_AddObjectToObject(root, "settings");
    cJSON_AddBoolToObject(st, "show_reasoning", g_show_reasoning);
    cJSON_AddBoolToObject(st, "notifications", g_notifications);
    cJSON_AddNumberToObject(st, "hotkey", g_hotkey);
    cJSON_AddBoolToObject(st, "close_to_tray", g_close_to_tray);
    cJSON_AddBoolToObject(st, "tray_hint_shown", g_tray_hint_shown);
    {
        char *uf = wide_to_utf8(g_ui_face), *mf = wide_to_utf8(g_mono_face);
        cJSON_AddStringToObject(st, "ui_font", uf ? uf : "");
        if (g_mono_chosen) cJSON_AddStringToObject(st, "mono_font", mf ? mf : "");
        free(uf);
        free(mf);
    }
    cJSON_AddNumberToObject(st, "ui_scale", g_ui_scale);
    cJSON_AddBoolToObject(st, "group_by_project", g_sb_projects);
    cJSON_AddBoolToObject(st, "undo_send", g_undo_send);
    cJSON_AddBoolToObject(st, "chime", g_chime);
    cJSON_AddBoolToObject(st, "suggest_notes", g_suggest_notes);
    settings_hooks_save(st);   /* each feature's own settings (SETTINGS_HOOK) */
    cJSON_AddBoolToObject(st, "terminal_pty", g_term_pty);
    if (g_linear_key[0]) cJSON_AddStringToObject(st, "linear_key", g_linear_key);
    if (g_linear_url[0]) cJSON_AddStringToObject(st, "linear_url", g_linear_url);
    cJSON_AddBoolToObject(st, "memory_suggest", g_memory_suggest);
    cJSON_AddNumberToObject(st, "ci_watch_seconds", g_ci_watch_seconds);
    if (g_last_server[0]) cJSON_AddStringToObject(st, "remote_server_last", g_last_server);
    cJSON_AddBoolToObject(st, "remote_on", g_remote_on);
    cJSON_AddBoolToObject(st, "remote_lan", g_remote_lan);
    cJSON_AddNumberToObject(st, "remote_port", g_remote_port);
    if (g_remote_token[0]) cJSON_AddStringToObject(st, "remote_token", g_remote_token);
    if (g_allow) cJSON_AddItemToObject(st, "allow_rules", cJSON_Duplicate(g_allow, 1));
    if (g_backlog) cJSON_AddItemToObject(st, "backlog", cJSON_Duplicate(g_backlog, 1));
    if (g_projset) cJSON_AddItemToObject(st, "projects", cJSON_Duplicate(g_projset, 1));
    if (g_routing) cJSON_AddItemToObject(st, "routing", cJSON_Duplicate(g_routing, 1));
    if (g_packs) cJSON_AddItemToObject(st, "packs", cJSON_Duplicate(g_packs, 1));
    if (g_auto_hist) cJSON_AddItemToObject(st, "auto_history", cJSON_Duplicate(g_auto_hist, 1));
    if (g_issue_links) cJSON_AddItemToObject(st, "issue_links", cJSON_Duplicate(g_issue_links, 1));
    { cJSON *lp = loops_to_json(); if (cJSON_GetArraySize(lp)) cJSON_AddItemToObject(st, "loops", lp); else cJSON_Delete(lp); }   /* work/loops.c */
    { cJSON *bt = batch_to_json(); if (bt) cJSON_AddItemToObject(st, "batch", bt); }   /* work/batches.c */
    if (g_auto_runs) cJSON_AddItemToObject(st, "automation_runs", cJSON_Duplicate(g_auto_runs, 1));
    if (g_spend) cJSON_AddItemToObject(st, "spend", cJSON_Duplicate(g_spend, 1));
    cJSON *pc = cJSON_AddArrayToObject(st, "collapsed_projects");
    for (int i = 0; i < g_nproj_collapsed; i++) { char *u = wide_to_utf8(g_proj_collapsed[i]); if (u) { cJSON_AddItemToArray(pc, cJSON_CreateString(u)); free(u); } }
    cJSON_AddNumberToObject(st, "zoom", g_zoom);
    cJSON_AddNumberToObject(st, "sidebar", g_sidebar_pref);
    cJSON_AddNumberToObject(st, "composer_h", g_composer_pref);
    cJSON *rf = cJSON_AddArrayToObject(st, "recent_folders");
    for (int i = 0; i < g_nrecent; i++) {
        char *u = wide_to_utf8(g_recent[i]);
        if (u) { cJSON_AddItemToArray(rf, cJSON_CreateString(u)); free(u); }
    }
    if (g_folder_defs) cJSON_AddItemToObject(st, "folder_defaults", cJSON_Duplicate(g_folder_defs, 1));
    if (g_hwnd) {   /* window position: the normal rect, plus whether it was maximized */
        WINDOWPLACEMENT wp;
        ZeroMemory(&wp, sizeof wp);
        wp.length = sizeof wp;
        if (GetWindowPlacement(g_hwnd, &wp)) {
            cJSON *w = cJSON_AddObjectToObject(st, "window");
            cJSON_AddNumberToObject(w, "left", wp.rcNormalPosition.left);
            cJSON_AddNumberToObject(w, "top", wp.rcNormalPosition.top);
            cJSON_AddNumberToObject(w, "right", wp.rcNormalPosition.right);
            cJSON_AddNumberToObject(w, "bottom", wp.rcNormalPosition.bottom);
            cJSON_AddBoolToObject(w, "maximized", wp.showCmd == SW_SHOWMAXIMIZED || IsZoomed(g_hwnd));
        }
    }
    cJSON *acpc = cJSON_AddObjectToObject(root, "acp_catalog");
    for (int pv = 0; pv < PROV_COUNT; pv++) {
        if (!IS_ACP(pv)) continue;
        AcpCatalog *c = &g_acp[pv];
        cJSON *o = cJSON_CreateObject();
        cJSON_AddStringToObject(o, "model_cfg", c->model_cfg);
        cJSON_AddStringToObject(o, "thought_cfg", c->thought_cfg);
        cJSON_AddStringToObject(o, "mode_cfg", c->mode_cfg);
        cJSON_AddBoolToObject(o, "modes_via_cfg", c->modes_via_cfg);
        const char *names[3] = { "models", "thoughts", "modes" };
        AcpChoice *lists[3] = { c->models, c->thoughts, c->modes };
        int counts[3] = { c->nmodels, c->nthoughts, c->nmodes };
        for (int k = 0; k < 3; k++) {
            cJSON *arr = cJSON_AddArrayToObject(o, names[k]);
            for (int i = 0; i < counts[k]; i++) {
                cJSON *e = cJSON_CreateObject();
                cJSON_AddStringToObject(e, "id", lists[k][i].id);
                cJSON_AddStringToObject(e, "name", lists[k][i].name);
                cJSON_AddStringToObject(e, "desc", lists[k][i].desc);
                cJSON_AddItemToArray(arr, e);
            }
        }
        cJSON_AddItemToObject(acpc, k_prov_names_a[pv], o);
    }
    if (g_claude_models_json) { cJSON *cm = cJSON_Parse(g_claude_models_json); if (cm) cJSON_AddItemToObject(root, "claude_models", cm); }   /* Claude Code's own model list (roadmap 68a) */
    cJSON *cxm = cJSON_AddArrayToObject(root, "codex_models");
    for (int i = 0; i < g_ncx; i++) {
        cJSON *m = cJSON_CreateObject(), *ef = cJSON_CreateArray();
        cJSON_AddStringToObject(m, "model", g_cx[i].model);
        cJSON_AddStringToObject(m, "name", g_cx[i].name);
        cJSON_AddStringToObject(m, "desc", g_cx[i].desc);
        cJSON_AddStringToObject(m, "default_effort", g_cx[i].def_effort);
        cJSON_AddBoolToObject(m, "is_default", g_cx[i].is_default);
        cJSON_AddBoolToObject(m, "hidden", g_cx[i].hidden);
        cJSON *cy = cJSON_AddArrayToObject(m, "cyber");
        for (int k = 0; k < g_cx[i].ncyber; k++) cJSON_AddItemToArray(cy, cJSON_CreateString(g_cx[i].cyber[k]));
        for (int k = 0; k < g_cx[i].neff; k++) {
            cJSON *e = cJSON_CreateObject();
            cJSON_AddStringToObject(e, "effort", g_cx[i].eff[k]);
            cJSON_AddStringToObject(e, "desc", g_cx[i].effdesc[k]);
            cJSON_AddItemToArray(ef, e);
        }
        cJSON_AddItemToObject(m, "efforts", ef);
        cJSON_AddItemToArray(cxm, m);
    }
    cJSON *tabs = cJSON_AddArrayToObject(root, "tabs");
    for (int i = 0; i < g_ntabs; i++) cJSON_AddItemToArray(tabs, cJSON_CreateString(g_tabs_list[i]->uid));
    cJSON *arr = cJSON_AddArrayToObject(root, "threads");
    for (int i = 0; i < g_nthreads; i++) {
        Thread *t = g_threads[i];
        if (t->scratch_for) continue;   /* helpers aren't kept */
        cJSON *o = cJSON_CreateObject();
        char *title = xstrdup(t->title), *folder = xstrdup(t->folder);
        cJSON_AddStringToObject(o, "uid", t->uid);
        cJSON_AddStringToObject(o, "title", title ? title : "");
        cJSON_AddStringToObject(o, "folder", folder ? folder : "");
        cJSON_AddNumberToObject(o, "mode", t->mode);
        cJSON_AddNumberToObject(o, "provider", t->provider);
        cJSON_AddStringToObject(o, "model_sel", t->model_sel);
        if (t->local_ep[0]) cJSON_AddStringToObject(o, "local_ep", t->local_ep);
        if (t->plain_own) cJSON_AddStringToObject(o, "plain", plain_level_name(t->plain_own - 1));
        cJSON_AddStringToObject(o, "effort_sel", t->effort_sel);
        cJSON_AddStringToObject(o, "cyber_sel", t->cyber_sel);
        cJSON_AddStringToObject(o, "acp_mode", t->acp_mode);
        if (t->review_of[0]) cJSON_AddStringToObject(o, "review_of", t->review_of);
        if (t->label) cJSON_AddNumberToObject(o, "label", t->label);
        if (t->extra_dirs) cJSON_AddStringToObject(o, "extra_dirs", t->extra_dirs);
        if (t->issue) cJSON_AddNumberToObject(o, "issue", t->issue);
        if (t->board_stage) cJSON_AddNumberToObject(o, "board", t->board_stage);
        if (t->nbm) { cJSON *bm = cJSON_AddArrayToObject(o, "bookmarks"); for (int k = 0; k < t->nbm; k++) cJSON_AddItemToArray(bm, cJSON_CreateNumber(t->bookmarks[k])); }
        if (cJSON_GetArraySize(t->review)) cJSON_AddItemToObject(o, "review", cJSON_Duplicate(t->review, 1));   /* git/review_notes.c */
        if (t->findings) cJSON_AddItemToObject(o, "findings", cJSON_Duplicate(t->findings, 1));   /* features/findings.c */
        if (t->budget > 0) cJSON_AddNumberToObject(o, "budget", t->budget);
        if (t->linear_id[0]) cJSON_AddStringToObject(o, "linear", t->linear_id);
        if (t->pub_id) { cJSON *pb = cJSON_AddObjectToObject(o, "published"); cJSON_AddStringToObject(pb, "host", t->pub_host); cJSON_AddNumberToObject(pb, "port", t->pub_port);
                         cJSON_AddStringToObject(pb, "token", t->pub_token); cJSON_AddNumberToObject(pb, "id", t->pub_id); }
        if (t->remote_id) { cJSON *rm = cJSON_AddObjectToObject(o, "remote"); cJSON_AddStringToObject(rm, "host", t->remote_host); cJSON_AddNumberToObject(rm, "port", t->remote_port);
                            cJSON_AddStringToObject(rm, "token", t->remote_token); cJSON_AddNumberToObject(rm, "id", t->remote_id); }
        if (t->after_uid[0] && t->after_msg) { cJSON *af = cJSON_AddObjectToObject(o, "after"); cJSON_AddStringToObject(af, "uid", t->after_uid); cJSON_AddStringToObject(af, "msg", t->after_msg); }
        if (t->wt_main[0]) {
            char *wm = xstrdup(t->wt_main);
            cJSON_AddStringToObject(o, "wt_main", wm ? wm : "");
            free(wm);
            cJSON_AddStringToObject(o, "wt_branch", t->wt_branch);
            cJSON_AddStringToObject(o, "wt_base", t->wt_base);
        }
        cJSON_AddStringToObject(o, "fork_from", t->fork_from);
        if (t->fork_at[0]) cJSON_AddStringToObject(o, "fork_at", t->fork_at);   /* (roadmap 67a) */
        if (t->fork_drops[0]) cJSON_AddStringToObject(o, "fork_drops", t->fork_drops);
        if (t->fork_revert[0]) cJSON_AddStringToObject(o, "fork_revert", t->fork_revert);
        { const char *cu = t->tn.cl_last_uuid[0] ? t->tn.cl_last_uuid : t->cl_uuid; if (*cu) cJSON_AddStringToObject(o, "cl_uuid", cu); }
        if (t->draft && *t->draft) {   /* unsent text survives a restart */
            char *d = wide_to_utf8(t->draft);
            if (d) { cJSON_AddStringToObject(o, "draft", d); free(d); }
        }
        cJSON_AddNumberToObject(o, "scroll_event", t->view.scroll_event);
        cJSON_AddBoolToObject(o, "scroll_bottom", t->view.scroll_bottom);
        cJSON_AddBoolToObject(o, "pinned", t->pinned);
        cJSON_AddNumberToObject(o, "pinned_at", (double)t->pinned_at);
        cJSON_AddNumberToObject(o, "ctx_used", t->ctx_used);
        cJSON_AddNumberToObject(o, "ctx_window", t->ctx_window);
        if (t->ctx_compact) cJSON_AddNumberToObject(o, "ctx_compact", t->ctx_compact);
        if (t->ctx_own) cJSON_AddTrueToObject(o, "ctx_own");
        if (t->compact_sel[0]) cJSON_AddStringToObject(o, "compact", t->compact_sel);   /* (roadmap 86) */
        if (t->fast_sel) cJSON_AddNumberToObject(o, "fast", t->fast_sel);   /* (roadmap 89) */
        cJSON_AddNumberToObject(o, "cost", t->cost_total);
        cJSON_AddNumberToObject(o, "tokens", t->tokens_total);
        cJSON_AddStringToObject(o, "session", t->session.id);
        cJSON_AddStringToObject(o, "model", t->model);
        cJSON_AddBoolToObject(o, "stashed", t->stashed);
        cJSON_AddBoolToObject(o, "archived", t->archived);
        cJSON_AddBoolToObject(o, "has_messages", t->has_messages);
        cJSON_AddNumberToObject(o, "created", (double)t->created);
        cJSON_AddNumberToObject(o, "updated", (double)t->updated);
        free(title); free(folder);
        cJSON_AddItemToArray(arr, o);
    }
    char *json = cJSON_Print(root);
    cJSON_Delete(root);
    if (!json) return;

    wchar_t path[MAX_PATH], tmp[MAX_PATH];
    _snwprintf(path, MAX_PATH - 1, L"%ls\\index.json", g_data_dir);
    _snwprintf(tmp, MAX_PATH - 1, L"%ls\\index.json.tmp", g_data_dir);
    FILE *f = _wfopen(tmp, L"wb");
    if (f) {
        fputs(json, f);
        fclose(f);
        MoveFileExW(tmp, path, MOVEFILE_REPLACE_EXISTING);
    }
    cJSON_free(json);
}

char *read_file(const wchar_t *path, size_t *len_out)
{
    FILE *f = _wfopen(path, L"rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (n < 0) { fclose(f); return NULL; }
    char *buf = malloc((size_t)n + 1);
    size_t got = buf ? fread(buf, 1, (size_t)n, f) : 0;
    fclose(f);
    if (!buf) return NULL;
    buf[got] = 0;
    if (len_out) *len_out = got;
    return buf;
}

Thread *thread_alloc(void)
{
    if (g_nthreads >= MAX_THREADS) return NULL;
    Thread *t = calloc(1, sizeof *t);
    t->id = g_next_id++;
    g_threads[g_nthreads++] = t;
    return t;
}

void load_index(void)
{
    wchar_t path[MAX_PATH];
    _snwprintf(path, MAX_PATH - 1, L"%ls\\index.json", g_data_dir);
    char *text = read_file(path, NULL);
    if (!text) return;
    cJSON *root = cJSON_Parse(text);
    free(text);
    if (!root) return;

    const cJSON *arr = cJSON_GetObjectItemCaseSensitive(root, "threads"), *o;
    cJSON_ArrayForEach(o, arr) {
        const char *uid = jstr(o, "uid");
        if (!uid) continue;
        Thread *t = thread_alloc();
        if (!t) break;
        t->hist_pos = -1;
        strncpy(t->uid, uid, sizeof t->uid - 1);
        u8_set(t->title, sizeof t->title, jstr(o, "title"));
        u8_set(t->folder, sizeof t->folder, jstr(o, "folder"));
        if (!t->title[0]) u8_set(t->title, sizeof t->title, "Untitled");
        const cJSON *pv = cJSON_GetObjectItemCaseSensitive(o, "provider");
        t->provider = cJSON_IsNumber(pv) && pv->valueint >= 0 && pv->valueint < PROV_COUNT ? pv->valueint : PROV_CLAUDE;
        if (jstr(o, "model_sel")) strncpy(t->model_sel, jstr(o, "model_sel"), sizeof t->model_sel - 1);
        if (jstr(o, "local_ep")) snprintf(t->local_ep, sizeof t->local_ep, "%s", jstr(o, "local_ep"));
        if (plain_level_parse(jstr(o, "plain")) >= 0) t->plain_own = plain_level_parse(jstr(o, "plain")) + 1;
        if (jstr(o, "effort_sel")) strncpy(t->effort_sel, jstr(o, "effort_sel"), sizeof t->effort_sel - 1);
        if (jstr(o, "cyber_sel")) strncpy(t->cyber_sel, jstr(o, "cyber_sel"), sizeof t->cyber_sel - 1);
        if (jstr(o, "acp_mode")) strncpy(t->acp_mode, jstr(o, "acp_mode"), sizeof t->acp_mode - 1);
        if (jstr(o, "review_of")) snprintf(t->review_of, sizeof t->review_of, "%s", jstr(o, "review_of"));
        { const cJSON *bs = cJSON_GetObjectItemCaseSensitive(o, "board"); t->board_stage = cJSON_IsNumber(bs) ? bs->valueint : 0; }
        { const cJSON *is = cJSON_GetObjectItemCaseSensitive(o, "issue"); t->issue = cJSON_IsNumber(is) ? is->valueint : 0; }
        { const char *xd = jstr(o, "extra_dirs"); free(t->extra_dirs); t->extra_dirs = xd && *xd ? xstrdup(xd) : NULL; }
        { const cJSON *lb = cJSON_GetObjectItemCaseSensitive(o, "label"); t->label = cJSON_IsNumber(lb) && lb->valueint > 0 && lb->valueint < 6 ? lb->valueint : 0; }
        { const cJSON *bm; t->nbm = 0; cJSON_ArrayForEach(bm, cJSON_GetObjectItemCaseSensitive(o, "bookmarks")) if (cJSON_IsNumber(bm) && t->nbm < 64) t->bookmarks[t->nbm++] = bm->valueint; }
        { const cJSON *rv = cJSON_GetObjectItemCaseSensitive(o, "review"); if (cJSON_IsArray(rv)) t->review = cJSON_Duplicate(rv, 1); }
        { const cJSON *fd = cJSON_GetObjectItemCaseSensitive(o, "findings"); if (cJSON_IsObject(fd)) t->findings = cJSON_Duplicate(fd, 1); }
        { double bg = cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(o, "budget")); t->budget = bg == bg && bg > 0 ? bg : 0; }
        if (jstr(o, "linear")) snprintf(t->linear_id, sizeof t->linear_id, "%s", jstr(o, "linear"));
        { const cJSON *rm = cJSON_GetObjectItemCaseSensitive(o, "remote");
          if (jstr(rm, "host")) { snprintf(t->remote_host, sizeof t->remote_host, "%s", jstr(rm, "host")); snprintf(t->remote_token, sizeof t->remote_token, "%s", jstr(rm, "token") ? jstr(rm, "token") : "");
                                  t->remote_port = (int)cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(rm, "port")); t->remote_id = (int)cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(rm, "id")); } }
        { const cJSON *pb = cJSON_GetObjectItemCaseSensitive(o, "published");   /* features/publish.c */
          if (jstr(pb, "host")) { snprintf(t->pub_host, sizeof t->pub_host, "%s", jstr(pb, "host")); snprintf(t->pub_token, sizeof t->pub_token, "%s", jstr(pb, "token") ? jstr(pb, "token") : "");
                                  t->pub_port = (int)cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(pb, "port")); t->pub_id = (int)cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(pb, "id")); } }
        { const cJSON *af = cJSON_GetObjectItemCaseSensitive(o, "after"); if (jstr(af, "uid") && jstr(af, "msg")) { snprintf(t->after_uid, sizeof t->after_uid, "%s", jstr(af, "uid")); t->after_msg = xstrdup(jstr(af, "msg")); } }
        if (jstr(o, "wt_main")) {
            u8_set(t->wt_main, sizeof t->wt_main, jstr(o, "wt_main"));
            snprintf(t->wt_branch, sizeof t->wt_branch, "%s", jstr(o, "wt_branch") ? jstr(o, "wt_branch") : "");
            snprintf(t->wt_base, sizeof t->wt_base, "%s", jstr(o, "wt_base") ? jstr(o, "wt_base") : "");
        }
        if (jstr(o, "fork_from")) strncpy(t->fork_from, jstr(o, "fork_from"), sizeof t->fork_from - 1);
        if (jstr(o, "fork_at")) snprintf(t->fork_at, sizeof t->fork_at, "%s", jstr(o, "fork_at"));   /* (roadmap 67a) */
        if (jstr(o, "fork_drops")) snprintf(t->fork_drops, sizeof t->fork_drops, "%s", jstr(o, "fork_drops"));
        if (jstr(o, "fork_revert")) snprintf(t->fork_revert, sizeof t->fork_revert, "%s", jstr(o, "fork_revert"));
        if (jstr(o, "cl_uuid")) snprintf(t->cl_uuid, sizeof t->cl_uuid, "%s", jstr(o, "cl_uuid"));
        t->pinned = cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(o, "pinned"));
        if (jstr(o, "draft") && *jstr(o, "draft")) t->draft = utf8_to_wide(jstr(o, "draft"));
        {
            const cJSON *se = cJSON_GetObjectItemCaseSensitive(o, "scroll_event"), *sb = cJSON_GetObjectItemCaseSensitive(o, "scroll_bottom");
            t->view.scroll_event = cJSON_IsNumber(se) ? se->valueint : 0;
            t->view.scroll_bottom = sb ? cJSON_IsTrue(sb) : TRUE;
        }
        {
            const cJSON *pa = cJSON_GetObjectItemCaseSensitive(o, "pinned_at"), *cu = cJSON_GetObjectItemCaseSensitive(o, "ctx_used"),
                        *cw = cJSON_GetObjectItemCaseSensitive(o, "ctx_window");
            if (cJSON_IsNumber(pa)) t->pinned_at = (long long)pa->valuedouble;
            if (cJSON_IsNumber(cu)) t->ctx_used = cu->valuedouble;
            if (cJSON_IsNumber(cw)) t->ctx_window = cw->valuedouble;
            const cJSON *cc = cJSON_GetObjectItemCaseSensitive(o, "ctx_compact");
            if (cJSON_IsNumber(cc)) t->ctx_compact = cc->valuedouble;
            t->ctx_own = cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(o, "ctx_own"));
            { const char *cs = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(o, "compact")); if (cs && compact_choice_valid(cs)) snprintf(t->compact_sel, sizeof t->compact_sel, "%s", cs); }   /* (roadmap 86) */
            { const cJSON *fs = cJSON_GetObjectItemCaseSensitive(o, "fast"); if (cJSON_IsNumber(fs) && fast_choice_valid(fs->valueint)) t->fast_sel = fs->valueint; }   /* (roadmap 89) */
        }
        const cJSON *cs = cJSON_GetObjectItemCaseSensitive(o, "cost"), *tk = cJSON_GetObjectItemCaseSensitive(o, "tokens");
        if (cJSON_IsNumber(cs)) t->cost_total = cs->valuedouble;
        if (cJSON_IsNumber(tk)) t->tokens_total = tk->valuedouble;
        const cJSON *m = cJSON_GetObjectItemCaseSensitive(o, "mode");
        t->mode = cJSON_IsNumber(m) && m->valueint >= 0 && m->valueint < mode_count(t->provider) ? m->valueint : 0;
        if (jstr(o, "session")) strncpy(t->session.id, jstr(o, "session"), sizeof t->session.id - 1);
        if (jstr(o, "model")) strncpy(t->model, jstr(o, "model"), sizeof t->model - 1);
        t->stashed = cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(o, "stashed"));
        t->archived = cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(o, "archived"));
        t->has_messages = cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(o, "has_messages"));
        const cJSON *c = cJSON_GetObjectItemCaseSensitive(o, "created"), *u = cJSON_GetObjectItemCaseSensitive(o, "updated");
        t->created = cJSON_IsNumber(c) ? (long long)c->valuedouble : now_unix();
        t->updated = cJSON_IsNumber(u) ? (long long)u->valuedouble : t->created;
    }
    const cJSON *st = cJSON_GetObjectItemCaseSensitive(root, "settings");
    if (st) {
        const cJSON *v;
        if ((v = cJSON_GetObjectItemCaseSensitive(st, "show_reasoning")) && cJSON_IsBool(v)) g_show_reasoning = cJSON_IsTrue(v);
        if ((v = cJSON_GetObjectItemCaseSensitive(st, "notifications")) && cJSON_IsBool(v)) g_notifications = cJSON_IsTrue(v);
        if ((v = cJSON_GetObjectItemCaseSensitive(st, "hotkey")) && cJSON_IsNumber(v) && v->valueint >= 0 && v->valueint < N_HOTKEYS)
            g_hotkey = v->valueint;
        g_close_to_tray = cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(st, "close_to_tray"));
        if ((v = cJSON_GetObjectItemCaseSensitive(st, "group_by_project")) && cJSON_IsBool(v)) g_sb_projects = cJSON_IsTrue(v);
        if ((v = cJSON_GetObjectItemCaseSensitive(st, "undo_send")) && cJSON_IsBool(v)) g_undo_send = cJSON_IsTrue(v);
        if ((v = cJSON_GetObjectItemCaseSensitive(st, "chime")) && cJSON_IsBool(v)) g_chime = cJSON_IsTrue(v);
        if ((v = cJSON_GetObjectItemCaseSensitive(st, "suggest_notes")) && cJSON_IsBool(v)) g_suggest_notes = cJSON_IsTrue(v);
        settings_hooks_load(st);
        if ((v = cJSON_GetObjectItemCaseSensitive(st, "terminal_pty")) && cJSON_IsBool(v)) g_term_pty = cJSON_IsTrue(v);
        if ((v = cJSON_GetObjectItemCaseSensitive(st, "linear_key")) && cJSON_IsString(v)) snprintf(g_linear_key, sizeof g_linear_key, "%s", v->valuestring);
        if ((v = cJSON_GetObjectItemCaseSensitive(st, "linear_url")) && cJSON_IsString(v)) snprintf(g_linear_url, sizeof g_linear_url, "%s", v->valuestring);
        if ((v = cJSON_GetObjectItemCaseSensitive(st, "memory_suggest")) && cJSON_IsBool(v)) g_memory_suggest = cJSON_IsTrue(v);
        if ((v = cJSON_GetObjectItemCaseSensitive(st, "ci_watch_seconds")) && cJSON_IsNumber(v) && v->valueint >= 2) g_ci_watch_seconds = v->valueint;
        if ((v = cJSON_GetObjectItemCaseSensitive(st, "remote_server_last")) && cJSON_IsString(v)) snprintf(g_last_server, sizeof g_last_server, "%s", v->valuestring);
        if ((v = cJSON_GetObjectItemCaseSensitive(st, "remote_on")) && cJSON_IsBool(v)) g_remote_on = cJSON_IsTrue(v);
        if ((v = cJSON_GetObjectItemCaseSensitive(st, "remote_lan")) && cJSON_IsBool(v)) g_remote_lan = cJSON_IsTrue(v);
        if ((v = cJSON_GetObjectItemCaseSensitive(st, "remote_port")) && cJSON_IsNumber(v) && v->valueint > 0 && v->valueint < 65536) g_remote_port = v->valueint;
        if ((v = cJSON_GetObjectItemCaseSensitive(st, "remote_token")) && cJSON_IsString(v)) snprintf(g_remote_token, sizeof g_remote_token, "%s", v->valuestring);
        const cJSON *ar = cJSON_GetObjectItemCaseSensitive(st, "allow_rules");
        if (ar) { if (g_allow) cJSON_Delete(g_allow); g_allow = cJSON_Duplicate(ar, 1); }
        const cJSON *rt = cJSON_GetObjectItemCaseSensitive(st, "routing");
        if (rt) { if (g_routing) cJSON_Delete(g_routing); g_routing = cJSON_Duplicate(rt, 1); }
        const cJSON *pk = cJSON_GetObjectItemCaseSensitive(st, "packs");   /* features/packs.c */
        if (cJSON_IsArray(pk)) { if (g_packs) cJSON_Delete(g_packs); g_packs = cJSON_Duplicate(pk, 1); }
        const cJSON *aru = cJSON_GetObjectItemCaseSensitive(st, "automation_runs");
        if (cJSON_IsObject(aru)) { if (g_auto_runs) cJSON_Delete(g_auto_runs); g_auto_runs = cJSON_Duplicate(aru, 1); }
        { const cJSON *ah = cJSON_GetObjectItemCaseSensitive(st, "auto_history"); if (cJSON_IsObject(ah)) { cJSON_Delete(g_auto_hist); g_auto_hist = cJSON_Duplicate(ah, 1); } }
        { const cJSON *il = cJSON_GetObjectItemCaseSensitive(st, "issue_links"); if (cJSON_IsObject(il)) { cJSON_Delete(g_issue_links); g_issue_links = cJSON_Duplicate(il, 1); } }
        const cJSON *sp = cJSON_GetObjectItemCaseSensitive(st, "spend");
        if (sp) { if (g_spend) cJSON_Delete(g_spend); g_spend = cJSON_Duplicate(sp, 1); }
        const cJSON *ps = cJSON_GetObjectItemCaseSensitive(st, "projects");
        if (ps) { if (g_projset) cJSON_Delete(g_projset); g_projset = cJSON_Duplicate(ps, 1); }
        const cJSON *bl = cJSON_GetObjectItemCaseSensitive(st, "backlog");
        if (bl) { if (g_backlog) cJSON_Delete(g_backlog); g_backlog = cJSON_Duplicate(bl, 1); }
        g_nproj_collapsed = 0;
        const cJSON *pcv;
        cJSON_ArrayForEach(pcv, cJSON_GetObjectItemCaseSensitive(st, "collapsed_projects"))
            if (cJSON_IsString(pcv) && g_nproj_collapsed < 64) utf8_to_wbuf(pcv->valuestring, g_proj_collapsed[g_nproj_collapsed++], MAX_PATH);
        g_tray_hint_shown = cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(st, "tray_hint_shown"));
        if ((v = cJSON_GetObjectItemCaseSensitive(st, "ui_scale")) && cJSON_IsNumber(v) && v->valueint >= 90 && v->valueint <= 150)
            g_ui_scale = v->valueint;
        if (jstr(st, "ui_font") && *jstr(st, "ui_font")) {
            wchar_t f[LF_FACESIZE];
            utf8_to_wbuf(jstr(st, "ui_font"), f, LF_FACESIZE);
            if (font_exists(f)) wcscpy(g_ui_face, f);
        }
        if (jstr(st, "mono_font") && *jstr(st, "mono_font")) {
            wchar_t f[LF_FACESIZE];
            utf8_to_wbuf(jstr(st, "mono_font"), f, LF_FACESIZE);
            if (font_exists(f)) { wcscpy(g_mono_face, f); g_mono_chosen = TRUE; }
        }
        if ((v = cJSON_GetObjectItemCaseSensitive(st, "zoom")) && cJSON_IsNumber(v) && v->valueint >= 60 && v->valueint <= 250)
            g_zoom = v->valueint;
        if ((v = cJSON_GetObjectItemCaseSensitive(st, "sidebar")) && cJSON_IsNumber(v) && v->valueint >= 200 && v->valueint <= 480)
            g_sidebar_pref = v->valueint;
        if ((v = cJSON_GetObjectItemCaseSensitive(st, "composer_h")) && cJSON_IsNumber(v) && v->valueint >= 0 && v->valueint <= 2000)
            g_composer_pref = v->valueint;
        const cJSON *rfv;
        g_nrecent = 0;
        cJSON_ArrayForEach(rfv, cJSON_GetObjectItemCaseSensitive(st, "recent_folders"))
            if (cJSON_IsString(rfv) && g_nrecent < 10) utf8_to_wbuf(rfv->valuestring, g_recent[g_nrecent++], MAX_PATH);
        const cJSON *fd = cJSON_GetObjectItemCaseSensitive(st, "folder_defaults");
        if (fd) { if (g_folder_defs) cJSON_Delete(g_folder_defs); g_folder_defs = cJSON_Duplicate(fd, 1); }
        const cJSON *w = cJSON_GetObjectItemCaseSensitive(st, "window");
        if (w) {
            const cJSON *l = cJSON_GetObjectItemCaseSensitive(w, "left"), *tp = cJSON_GetObjectItemCaseSensitive(w, "top"),
                        *r = cJSON_GetObjectItemCaseSensitive(w, "right"), *b = cJSON_GetObjectItemCaseSensitive(w, "bottom");
            if (cJSON_IsNumber(l) && cJSON_IsNumber(tp) && cJSON_IsNumber(r) && cJSON_IsNumber(b) &&
                r->valueint - l->valueint >= 400 && b->valueint - tp->valueint >= 300) {
                SetRect(&g_win_rect, l->valueint, tp->valueint, r->valueint, b->valueint);
                g_win_saved = TRUE;
                g_win_max = cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(w, "maximized"));
            }
        }
    }
    const cJSON *acpc = cJSON_GetObjectItemCaseSensitive(root, "acp_catalog");
    for (int pv = 0; acpc && pv < PROV_COUNT; pv++) {
        if (!IS_ACP(pv)) continue;
        const cJSON *ao = cJSON_GetObjectItemCaseSensitive(acpc, k_prov_names_a[pv]);
        if (!ao) continue;
        AcpCatalog *c = &g_acp[pv];
        memset(c, 0, sizeof *c);
        snprintf(c->model_cfg, sizeof c->model_cfg, "%s", jstr(ao, "model_cfg") ? jstr(ao, "model_cfg") : "");
        snprintf(c->thought_cfg, sizeof c->thought_cfg, "%s", jstr(ao, "thought_cfg") ? jstr(ao, "thought_cfg") : "");
        snprintf(c->mode_cfg, sizeof c->mode_cfg, "%s", jstr(ao, "mode_cfg") ? jstr(ao, "mode_cfg") : "");
        c->modes_via_cfg = cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(ao, "modes_via_cfg"));
        const char *names[3] = { "models", "thoughts", "modes" };
        AcpChoice *lists[3] = { c->models, c->thoughts, c->modes };
        int caps[3] = { ACP_MAX_MODELS, 12, 16 }, *counts[3] = { &c->nmodels, &c->nthoughts, &c->nmodes };
        for (int k = 0; k < 3; k++) {
            const cJSON *e;
            cJSON_ArrayForEach(e, cJSON_GetObjectItemCaseSensitive(ao, names[k])) {
                if (*counts[k] >= caps[k] || !jstr(e, "id")) continue;
                AcpChoice *ch = &lists[k][(*counts[k])++];
                snprintf(ch->id, sizeof ch->id, "%s", jstr(e, "id"));
                snprintf(ch->name, sizeof ch->name, "%s", jstr(e, "name") ? jstr(e, "name") : jstr(e, "id"));
                snprintf(ch->desc, sizeof ch->desc, "%s", jstr(e, "desc") ? jstr(e, "desc") : "");
            }
        }
    }
    { const cJSON *cm = cJSON_GetObjectItemCaseSensitive(root, "claude_models"); if (cJSON_IsArray(cm)) { char *s = cJSON_PrintUnformatted(cm); if (s) claude_models_set(s); free(s); } }   /* (roadmap 68a) */
    const cJSON *cxm = cJSON_GetObjectItemCaseSensitive(root, "codex_models"), *mm;
    g_ncx = 0;
    cJSON_ArrayForEach(mm, cxm) {
        if (g_ncx >= MAX_CX_MODELS || !jstr(mm, "model")) continue;
        CxModel *c = &g_cx[g_ncx++];
        memset(c, 0, sizeof *c);
        strncpy(c->model, jstr(mm, "model"), sizeof c->model - 1);
        if (jstr(mm, "name")) strncpy(c->name, jstr(mm, "name"), sizeof c->name - 1);
        if (jstr(mm, "desc")) strncpy(c->desc, jstr(mm, "desc"), sizeof c->desc - 1);
        if (jstr(mm, "default_effort")) strncpy(c->def_effort, jstr(mm, "default_effort"), sizeof c->def_effort - 1);
        c->is_default = cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(mm, "is_default"));
        c->hidden = cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(mm, "hidden"));
        const cJSON *cyv;
        cJSON_ArrayForEach(cyv, cJSON_GetObjectItemCaseSensitive(mm, "cyber"))
            if (cJSON_IsString(cyv) && c->ncyber < 4) strncpy(c->cyber[c->ncyber++], cyv->valuestring, 15);
        const cJSON *e;
        cJSON_ArrayForEach(e, cJSON_GetObjectItemCaseSensitive(mm, "efforts")) {
            if (c->neff >= MAX_CX_EFFORTS || !jstr(e, "effort")) continue;
            strncpy(c->eff[c->neff], jstr(e, "effort"), sizeof c->eff[0] - 1);
            if (jstr(e, "desc")) strncpy(c->effdesc[c->neff], jstr(e, "desc"), sizeof c->effdesc[0] - 1);
            c->neff++;
        }
    }
    const cJSON *tabs = cJSON_GetObjectItemCaseSensitive(root, "tabs"), *tu;
    cJSON_ArrayForEach(tu, tabs) {
        if (!cJSON_IsString(tu)) continue;
        for (int i = 0; i < g_nthreads; i++)
            if (!strcmp(g_threads[i]->uid, tu->valuestring) && tab_index(g_threads[i]) < 0)
                g_tabs_list[g_ntabs++] = g_threads[i];
    }
    const char *cur = jstr(root, "current");
    for (int i = 0; cur && i < g_nthreads; i++) if (!strcmp(g_threads[i]->uid, cur)) g_cur = g_threads[i];
    {   /* loops and a task batch that were running when c3code closed: back, paused (work/loops.c, work/batches.c) */
        const cJSON *sv = cJSON_GetObjectItemCaseSensitive(root, "settings");
        loops_from_json(cJSON_GetObjectItemCaseSensitive(sv, "loops"));
        batch_from_json(cJSON_GetObjectItemCaseSensitive(sv, "batch"));
    }
    cJSON_Delete(root);
}

void write_text_file(const wchar_t *path, const char *text)
{
    FILE *f = _wfopen(path, L"wb");
    if (f) { for (const char *q = text; *q; q++) if (*q != '\r') fputc(*q, f); fclose(f); }
}

/* ---- features' own settings: they register, storage runs them (no feature is named here) ---- */

static const SettingsHook *g_shooks[48];
static int g_nshooks;
void settings_hook_register(const SettingsHook *h) { if (g_nshooks < 48) g_shooks[g_nshooks++] = h; }
void settings_hooks_save(cJSON *st) { for (int i = 0; i < g_nshooks; i++) if (g_shooks[i]->save) g_shooks[i]->save(st); }
void settings_hooks_load(const cJSON *st) { for (int i = 0; i < g_nshooks; i++) if (g_shooks[i]->load) g_shooks[i]->load(st); }
