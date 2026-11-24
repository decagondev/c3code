/* c3code: features/packs.c. Team packs (roadmap 16a): a team's rules, recipes, plugins, model routing and MCP servers,
 * from a git repository (work/pack_core reads, merges and fetches them). Added after you've seen what a pack brings, kept
 * in <data>\packs\<name>, checked for a newer version once a day and applied again. Its plugins and MCP servers are read
 * from its folder (features/plugins.c, core/mcp_config.c); its recipes are a part of recipes.md; its routing fills the
 * agents you haven't set; its rules go into a project's AGENTS.md when you ask, and stay up to date there. */
#include "app/c3.h"
#include "work/pack_core.h"

static void packs_dir(wchar_t *out) { _snwprintf(out, MAX_PATH - 1, L"%ls\\packs", g_data_dir); out[MAX_PATH - 1] = 0; }

static const char *pk_dir(const cJSON *p) { return jstr(p, "dir") ? jstr(p, "dir") : ""; }

int packs_plugin_dirs(char (*out)[1100], int max)
{
    int n = 0;
    const cJSON *p;
    cJSON_ArrayForEach(p, g_packs) {
        if (n >= max) break;
        snprintf(out[n], 1100, "%s\\plugins", pk_dir(p));
        wchar_t w[MAX_PATH];
        utf8_to_wbuf(out[n], w, MAX_PATH);
        if (GetFileAttributesW(w) != INVALID_FILE_ATTRIBUTES) n++;   /* (scanning makes the folder: only the ones that are there) */
    }
    return n;
}

int packs_mcp_jsons(char **out, int max)
{
    int n = 0;
    const cJSON *p;
    cJSON_ArrayForEach(p, g_packs) if (n < max && (out[n] = pack_file(pk_dir(p), "mcp.json"))) n++;
    return n;
}

__attribute__((constructor)) static void packs_ctor(void) { g_packs_mcp = packs_mcp_jsons; }   /* core/mcp_config.c merges them */

/* a pack's rules in a project's AGENTS.md (CLAUDE.md importing it, so Claude reads them too); body NULL takes them out */
static void rules_write(const char *top, const char *name, const char *version, const char *body) { pack_rules_apply(top, name, version, body); }   /* work/pack_core */

static void recipes_write(const char *name, const char *version, const char *body)   /* its part of recipes.md */
{
    wchar_t rp[MAX_PATH];
    recipes_path(rp);
    char *cur = read_file(rp, NULL), *out = pack_section_merge(cur, name, version, body);
    write_text_file(rp, out);
    free(cur);
    free(out);
}

static void pack_apply(cJSON *p)   /* what the pack brings, in use (again, after an update) */
{
    const char *name = jstr(p, "name"), *ver = jstr(p, "version");
    char *rec = pack_file(pk_dir(p), "recipes.md"), *rules = pack_file(pk_dir(p), "AGENTS.md"), *rt = pack_file(pk_dir(p), "routing.json");
    recipes_write(name, ver, rec && *rec ? rec : NULL);
    cJSON *rj = rt ? cJSON_Parse(rt) : NULL;
    if (rj) {   /* the agents you haven't set (routing's keys are the providers' numbers; a pack may name them) */
        cJSON *mine = g_routing ? g_routing : (g_routing = cJSON_CreateObject()), *num = cJSON_CreateObject(), *x;
        cJSON_ArrayForEach(x, rj) {
            int pv = -1;
            for (int k = 0; k < PROV_COUNT && pv < 0; k++) if (!_stricmp(x->string, k_prov_names_a[k])) pv = k;
            char key[12];
            snprintf(key, sizeof key, "%d", pv >= 0 ? pv : atoi(x->string));
            if (pv >= 0 || (x->string[0] >= '0' && x->string[0] <= '9')) cJSON_AddItemToObject(num, key, cJSON_Duplicate(x, 1));
        }
        pack_routing_merge(mine, num);
        cJSON_Delete(num);
        cJSON_Delete(rj);
    }
    const cJSON *pr;
    cJSON_ArrayForEach(pr, cJSON_GetObjectItemCaseSensitive(p, "rules")) if (cJSON_IsString(pr)) rules_write(pr->valuestring, name, ver, rules && *rules ? rules : NULL);
    free(rec);
    free(rules);
    free(rt);
    plugins_load();   /* its plugins, from its folder */
    save_index();
}

static void cmd_pack_add_run(Thread *t)
{
    (void)t;
    wchar_t src[600] = L"";
    g_prompt_ok_label = L"Fetch";
    BOOL ok = prompt_text(L"Add a team pack", L"Where it is: a git repository's address (https://..., git@...) or a folder with a git repository.", src, 600);
    g_prompt_ok_label = NULL;
    if (!ok || !src[0]) return;
    wchar_t dir[MAX_PATH], tmp[MAX_PATH];
    packs_dir(dir);
    CreateDirectoryW(dir, NULL);
    _snwprintf(tmp, MAX_PATH - 1, L"%ls\\_new-%lu", dir, GetTickCount());
    tmp[MAX_PATH - 1] = 0;
    char *s8 = wide_to_utf8(src), *t8 = wide_to_utf8(tmp), err[300] = "";
    SetCursor(LoadCursorW(NULL, IDC_WAIT));
    BOOL got = pack_fetch(s8, t8, err, sizeof err);   /* a clone: a few seconds at most */
    PackManifest m = { 0 };
    char *pj = got ? pack_file(t8, "pack.json") : NULL;
    if (got && !pack_manifest_parse(pj, &m)) { snprintf(err, sizeof err, "It isn't a team pack: %s.", pj ? m.error : "there's no pack.json at its top"); got = FALSE; }
    free(pj);
    const cJSON *p;
    cJSON_ArrayForEach(p, g_packs) if (got && !_stricmp(jstr(p, "name") ? jstr(p, "name") : "", m.name)) { snprintf(err, sizeof err, "%s is added already: Ctrl+K > Update team packs.", m.name); got = FALSE; }
    if (got) {
        PackContents c;
        pack_contents(t8, &c);
        char sum[600], q[1000];
        pack_summary(&m, &c, sum, sizeof sum);
        snprintf(q, sizeof q, "%s%s%s\n\n%s%sAdd it? It's kept up to date from %s.", sum, m.desc[0] ? "\n\n" : "", m.desc,
                 c.plugins ? "Its plugins still ask before they first run. " : "", c.rules ? "Its rules go into a project only when you ask (Ctrl+K > Use the team's rules in this project). " : "", s8);
        wchar_t *wq = utf8_to_wide(q);
        BOOL yes = MessageBoxW(g_hwnd, wq ? wq : L"", L"c3code: a team pack", MB_ICONQUESTION | MB_YESNO) == IDYES;
        free(wq);
        if (yes) {
            char slug[80], final8[1100];
            pack_slug(m.name, slug, sizeof slug);
            wchar_t fin[MAX_PATH], ws[80];
            utf8_to_wbuf(slug, ws, 80);
            _snwprintf(fin, MAX_PATH - 1, L"%ls\\%ls", dir, ws);
            fin[MAX_PATH - 1] = 0;
            if (!MoveFileW(tmp, fin)) { snprintf(err, sizeof err, "Couldn't keep it in the packs folder (a folder named %s is there already?).", slug); got = FALSE; }
            else {
                char *f8 = wide_to_utf8(fin);
                snprintf(final8, sizeof final8, "%s", f8 ? f8 : "");
                free(f8);
                if (!g_packs) g_packs = cJSON_CreateArray();
                cJSON *e = cJSON_CreateObject();
                cJSON_AddStringToObject(e, "name", m.name);
                cJSON_AddStringToObject(e, "slug", slug);
                cJSON_AddStringToObject(e, "version", m.version);
                cJSON_AddStringToObject(e, "source", s8);
                cJSON_AddStringToObject(e, "dir", final8);
                cJSON_AddArrayToObject(e, "rules");
                cJSON_AddItemToArray(g_packs, e);
                pack_apply(e);
                _snwprintf(g_flash, 119, L"Team pack added: %hs %hs", m.name, m.version);
                g_flash[119] = 0;
                g_flash_tick = GetTickCount();
            }
        } else got = FALSE, err[0] = 0;
    }
    SetCursor(LoadCursorW(NULL, IDC_ARROW));
    if (!got) {   /* not kept: the fetched copy goes */
        SHFILEOPSTRUCTW op = { 0 };
        wchar_t from[MAX_PATH + 2] = { 0 };
        wcsncpy(from, tmp, MAX_PATH - 1);
        op.wFunc = FO_DELETE; op.pFrom = from; op.fFlags = FOF_NO_UI;
        if (GetFileAttributesW(tmp) != INVALID_FILE_ATTRIBUTES) SHFileOperationW(&op);
        if (err[0]) { wchar_t *w = utf8_to_wide(err); MessageBoxW(g_hwnd, w ? w : L"", APP_TITLE, MB_ICONWARNING | MB_OK); free(w); }
    }
    free(s8);
    free(t8);
}
CMD(k_cmd_pack_add, 71, L"Add a team pack\x2026", L"a team's rules, recipes, plugins, model routing and MCP servers, from a git repository", NULL, NULL, NULL, NULL, cmd_pack_add_run)

static BOOL cmd_packs_when(Thread *t) { (void)t; return cJSON_GetArraySize(g_packs) > 0; }
static void cmd_packs_run(Thread *t)   /* what's added, from where, what each brings */
{
    (void)t;
    char b[3000];
    size_t L = (size_t)snprintf(b, sizeof b, "Team packs (kept up to date once a day; Ctrl+K > Update team packs to look now):\n");
    const cJSON *p;
    cJSON_ArrayForEach(p, g_packs) {
        PackManifest m = { 0 };
        PackContents c;
        snprintf(m.name, sizeof m.name, "%s", jstr(p, "name") ? jstr(p, "name") : "");
        snprintf(m.version, sizeof m.version, "%s", jstr(p, "version") ? jstr(p, "version") : "");
        pack_contents(pk_dir(p), &c);
        char sum[600];
        pack_summary(&m, &c, sum, sizeof sum);
        int nr = cJSON_GetArraySize(cJSON_GetObjectItemCaseSensitive(p, "rules"));
        if (L < sizeof b) L += (size_t)snprintf(b + L, sizeof b - L, "\n\x95 %s\n   From %s.%s", sum, jstr(p, "source") ? jstr(p, "source") : "?",
                                                nr ? (nr == 1 ? " Its rules are in 1 project." : " Its rules are in several projects.") : "");
    }
    wchar_t *w = utf8_to_wide(b);
    MessageBoxW(g_hwnd, w ? w : L"", L"c3code: team packs", MB_ICONINFORMATION | MB_OK);
    free(w);
}
CMD(k_cmd_packs, 72, L"Team packs", L"what's added, from where, what each brings", NULL, NULL, NULL, cmd_packs_when, cmd_packs_run)

/* ---- updates: in the background, once a day (and when you ask) ---- */

typedef struct { int n, manual; char dir[8][1100], have[8][32], newv[8][32]; int st[8]; char err[8][200]; } PkCheck;

static void check_deliver(void *arg)   /* main thread: the newer ones, applied; said */
{
    PkCheck *c = arg;
    char said[600] = "";
    size_t L = 0;
    int updated = 0, failed = 0;
    for (int i = 0; i < c->n; i++) {
        cJSON *p = NULL, *x;
        cJSON_ArrayForEach(x, g_packs) if (!strcmp(pk_dir(x), c->dir[i])) p = x;
        if (!p) continue;
        if (c->st[i] < 0) { failed++; continue; }
        if (c->st[i] == 1) {
            cJSON_ReplaceItemInObjectCaseSensitive(p, "version", cJSON_CreateString(c->newv[i]));
            pack_apply(p);   /* recipes, routing, plugins, rules in its projects: from the new version */
            if (L < sizeof said) L += (size_t)snprintf(said + L, sizeof said - L, "%s%s %s \xE2\x86\x92 %s", updated ? ", " : "", jstr(p, "name"), c->have[i], c->newv[i]);
            updated++;
        }
    }
    if (updated) {
        char m[700];
        snprintf(m, sizeof m, "Team pack%s updated: %s.", updated == 1 ? "" : "s", said);
        wchar_t *w = utf8_to_wide(m);
        wcsncpy(g_flash, w ? w : L"", 119);
        g_flash[119] = 0;
        free(w);
        g_flash_tick = GetTickCount();
        if (g_cur) log_c3(g_cur, "info", m);
    } else if (c->manual) {
        _snwprintf(g_flash, 119, failed ? L"Team packs: %d couldn't be reached; the rest are up to date" : L"Team packs: all up to date", failed);
        g_flash[119] = 0;
        g_flash_tick = GetTickCount();
    }
    InvalidateRect(g_hwnd, &g_rc_status, FALSE);
    free(c);
}

static void check_worker(void *arg)
{
    PkCheck *c = arg;
    for (int i = 0; i < c->n; i++) {
        c->st[i] = pack_update_check(c->dir[i], c->have[i], c->newv[i], sizeof c->newv[i], c->err[i], sizeof c->err[i]);
        if (c->st[i] == 1 && !pack_update(c->dir[i])) c->st[i] = -1;
    }
    if (!pl_post_main(check_deliver, c)) free(c);
}

static void packs_check(BOOL manual)
{
    PkCheck *c = calloc(1, sizeof *c);
    c->manual = manual;
    const cJSON *p;
    cJSON_ArrayForEach(p, g_packs) if (c->n < 8) {
        snprintf(c->dir[c->n], sizeof c->dir[0], "%s", pk_dir(p));
        snprintf(c->have[c->n], sizeof c->have[0], "%s", jstr(p, "version") ? jstr(p, "version") : "0");
        c->n++;
    }
    if (!c->n) { free(c); return; }
    pl_thread_start(check_worker, c);
}

static void cmd_pack_update_run(Thread *t) { (void)t; packs_check(TRUE); wcscpy(g_flash, L"Looking for newer team packs\x2026"); g_flash_tick = GetTickCount(); }
CMD(k_cmd_pack_update, 73, L"Update team packs", L"a newer version of each, applied", NULL, NULL, NULL, cmd_packs_when, cmd_pack_update_run)

void packs_start(void)   /* once a day, at start-up */
{
    if (!cJSON_GetArraySize(g_packs)) return;
    time_t now = time(NULL), last = 0;
    const cJSON *p;
    cJSON_ArrayForEach(p, g_packs) { double v = cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(p, "checked")); if (v == v && v > last) last = (time_t)v; }
    if (now - last < 86400) return;
    cJSON_ArrayForEach(p, g_packs) {
        if (cJSON_GetObjectItemCaseSensitive(p, "checked")) cJSON_ReplaceItemInObjectCaseSensitive((cJSON *)p, "checked", cJSON_CreateNumber((double)now));
        else cJSON_AddNumberToObject((cJSON *)p, "checked", (double)now);
    }
    save_index();
    packs_check(FALSE);
}

/* ---- a pack's rules in this project; a pack removed ---- */

static BOOL project_top(Thread *t, char *out, size_t cap)
{
    wchar_t top[MAX_PATH];
    const wchar_t *base = t->wt_main[0] ? WT(t->wt_main) : WT(t->folder);
    if (!git_toplevel_w(base, top)) { wcsncpy(top, base, MAX_PATH - 1); top[MAX_PATH - 1] = 0; }
    char *u = wide_to_utf8(top);
    snprintf(out, cap, "%s", u ? u : "");
    free(u);
    return out[0] != 0;
}

static cJSON *pack_with_rules_not_in(Thread *t)   /* a pack with rules this project hasn't taken yet */
{
    char top[1100];
    if (!t || !project_top(t, top, sizeof top)) return NULL;
    cJSON *p;
    cJSON_ArrayForEach(p, g_packs) {
        char *r = pack_file(pk_dir(p), "AGENTS.md");
        BOOL has = r && *r;
        free(r);
        if (!has) continue;
        BOOL in = FALSE;
        const cJSON *x;
        cJSON_ArrayForEach(x, cJSON_GetObjectItemCaseSensitive(p, "rules")) if (cJSON_IsString(x) && !_stricmp(x->valuestring, top)) in = TRUE;
        if (!in) return p;
    }
    return NULL;
}

static BOOL cmd_rules_when(Thread *t) { return pack_with_rules_not_in(t) != NULL; }
static void cmd_rules_run(Thread *t)
{
    cJSON *p = pack_with_rules_not_in(t);
    char top[1100];
    if (!p || !project_top(t, top, sizeof top)) return;
    cJSON *rl = cJSON_GetObjectItemCaseSensitive(p, "rules");
    if (!rl) rl = cJSON_AddArrayToObject(p, "rules");
    cJSON_AddItemToArray(rl, cJSON_CreateString(top));
    char *rules = pack_file(pk_dir(p), "AGENTS.md");
    rules_write(top, jstr(p, "name"), jstr(p, "version"), rules);
    free(rules);
    save_index();
    char m[300];
    snprintf(m, sizeof m, "The %s team pack's rules are in this project's AGENTS.md now (CLAUDE.md imports it), and they follow the pack's updates.", jstr(p, "name"));
    log_c3(t, "info", m);
}
CMD(k_cmd_pack_rules, 74, L"Use the team's rules in this project", L"the team pack's AGENTS.md, in this project's: kept up to date", NULL, NULL, NULL, cmd_rules_when, cmd_rules_run)

static void cmd_pack_remove_run(Thread *t)
{
    (void)t;
    wchar_t name[80] = L"";
    if (cJSON_GetArraySize(g_packs) == 1) utf8_to_wbuf(jstr(cJSON_GetArrayItem(g_packs, 0), "name"), name, 80);
    g_prompt_ok_label = L"Remove";
    BOOL ok = prompt_text(L"Remove a team pack", L"Its name. Its recipes, plugins and rules go; routing it set stays (it's yours now).", name, 80);
    g_prompt_ok_label = NULL;
    if (!ok) return;
    char *n8 = wide_to_utf8(name);
    int idx = -1, i = 0;
    cJSON *p, *found = NULL;
    cJSON_ArrayForEach(p, g_packs) { if (idx < 0 && n8 && !_stricmp(jstr(p, "name") ? jstr(p, "name") : "", n8)) { idx = i; found = p; } i++; }
    if (!found) { MessageBoxW(g_hwnd, L"No team pack by that name (Ctrl+K > Team packs lists them).", APP_TITLE, MB_ICONWARNING | MB_OK); free(n8); return; }
    const char *nm = jstr(found, "name");
    recipes_write(nm, NULL, NULL);
    const cJSON *x;
    cJSON_ArrayForEach(x, cJSON_GetObjectItemCaseSensitive(found, "rules")) if (cJSON_IsString(x)) rules_write(x->valuestring, nm, NULL, NULL);
    wchar_t from[MAX_PATH + 2] = { 0 };
    utf8_to_wbuf(pk_dir(found), from, MAX_PATH);
    SHFILEOPSTRUCTW op = { 0 };
    op.wFunc = FO_DELETE; op.pFrom = from; op.fFlags = FOF_NO_UI;
    SHFileOperationW(&op);
    _snwprintf(g_flash, 119, L"Team pack removed: %ls", name);
    g_flash[119] = 0;
    g_flash_tick = GetTickCount();
    cJSON_DeleteItemFromArray(g_packs, idx);
    plugins_load();
    save_index();
    free(n8);
}
CMD(k_cmd_pack_remove, 75, L"Remove a team pack\x2026", NULL, NULL, NULL, NULL, cmd_packs_when, cmd_pack_remove_run)
