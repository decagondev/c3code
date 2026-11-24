/* c3code: features/plugins.c. Plugins: a folder in %APPDATA%\c3code\plugins with a plugin.json (work/plugin_manifest)
 * whose commands join Ctrl+K and whose items join a project's, the transcript's or the settings menu. A command runs in
 * the plugin's folder, in the background, with the thread's details in C3_* environment variables; its output goes to
 * the thread, the agent, the message box or the status bar. A plugin is code: the first run asks, and the answer is
 * kept for that exact manifest (its SHA-256), so a changed plugin asks again. */
#include "app/c3.h"
#include "work/plugins_core.h"

typedef struct Plugin Plugin;
typedef struct { Plugin *pl; int k; Command cmd; MenuItem mi; wchar_t title[120], sub[200]; } PluginCmd;
struct Plugin { PluginInfo info; PluginCmd cmds[PLUGIN_MAX_ENTRIES]; };   /* work/plugins_core read it */
static Plugin *g_plugins[PLUGINS_MAX];
static int g_nplugins;
static char *g_trusted;   /* the trusted manifests' hashes, one per line (work/plugins_core) */

typedef struct { int tid, output; char title[120], *out; int code, ran; PluginInfo info; int k; PluginCtx c; char *ctxs[6]; } PlugJob;
static void plug_deliver(void *arg);
static void plug_worker(void *arg)   /* a background thread: work/plugins_core runs it */
{
    PlugJob *j = arg;
    j->out = plugin_run(&j->info, j->k, &j->c, &j->code, &j->ran);
    if (!pl_post_main(plug_deliver, j)) { free(j->out); for (int i = 0; i < 6; i++) free(j->ctxs[i]); free(j); }
}

static void plug_deliver(void *arg)   /* the output, where the plugin said (work/plugins_core decides, in its words) */
{
    PlugJob *j = arg;
    Thread *t = thread_by_id(j->tid);
    char *m;
    int where = plugin_result(j->title, j->output, j->ran, j->code, j->out, t != NULL, &m);
    if (where == PR_ERROR) { if (t) log_c3(t, "error", m); else MessageBoxA(g_hwnd, m, "c3code", MB_ICONWARNING | MB_OK); }
    else if (where == PR_SEND) { if (t->session.busy) composer_set(m); else send_text(t, m, NULL, NULL); }
    else if (where == PR_COMPOSER) composer_set(m);
    else if (where == PR_NOTIFY) {
        wchar_t *w = utf8_to_wide(m);
        wcsncpy(g_flash, w ? w : L"", 119);
        g_flash[119] = 0;
        free(w);
        g_flash_tick = GetTickCount();
        InvalidateRect(g_hwnd, &g_rc_status, FALSE);
    } else log_c3(t, "info", m);
    free(m);
    free(j->out);
    for (int i = 0; i < 6; i++) free(j->ctxs[i]);
    free(j);
}

static void plug_run(PluginCmd *pc, Thread *t, const MenuCtx *mc)
{
    Plugin *p = pc->pl;
    const PluginEntry *e = &p->info.def.e[pc->k];
    if (!plugin_trusted(g_trusted, p->info.hash)) {   /* a plugin is code: ask, once per version of its manifest */
        char q[2400];
        plugin_question(&p->info, pc->k, "your computer", q, sizeof q);
        wchar_t *wq = utf8_to_wide(q);
        int yes = MessageBoxW(g_hwnd, wq ? wq : L"", L"c3code: a plugin", MB_ICONWARNING | MB_YESNO | MB_DEFBUTTON2) == IDYES;
        free(wq);
        if (!yes) return;
        char *tr = plugin_trust_add(g_trusted, p->info.hash);
        free(g_trusted);
        g_trusted = tr;
        save_index();
    }
    PlugJob *j = calloc(1, sizeof *j);
    j->tid = t ? t->id : 0;
    j->output = e->output;
    snprintf(j->title, sizeof j->title, "%s", e->title);
    j->info = p->info;
    j->k = pc->k;
    char *dd = wide_to_utf8(g_data_dir);
    j->c.data_dir = j->ctxs[0] = dd;
    if (t) {
        j->c.folder = j->ctxs[1] = xstrdup(t->folder);
        j->c.title = j->ctxs[2] = xstrdup(t->title);
        j->c.agent = j->ctxs[3] = xstrdup(k_prov_names_a[t->provider]);
    }
    if (mc && mc->folder) j->c.project = j->ctxs[4] = wide_to_utf8(mc->folder);
    if (mc && mc->event_json) {
        cJSON *ej = cJSON_Parse(mc->event_json);
        const char *tx = ej ? jstr(ej, "text") : NULL;
        j->c.message = j->ctxs[5] = xstrdup(tx ? tx : "");
        cJSON_Delete(ej);
    }
    pl_thread_start(plug_worker, j);
}

static BOOL plug_when(const PluginEntry *e, Thread *t) { return e->when == PW_ALWAYS || (t && (e->when == PW_THREAD || (e->when == PW_GIT && t->git_repo))); }
static BOOL cmd_when(Thread *t, void *ctx) { PluginCmd *pc = ctx; return plug_when(&pc->pl->info.def.e[pc->k], t); }
static void cmd_run(Thread *t, void *ctx) { plug_run(ctx, t, NULL); }
static BOOL mi_when(const MenuCtx *c, void *ctx) { PluginCmd *pc = ctx; return plug_when(&pc->pl->info.def.e[pc->k], c->t); }
static void mi_run(const MenuCtx *c, void *ctx) { plug_run(ctx, c->t, c); }

static void plugins_unload(void)
{
    for (int i = 0; i < g_nplugins; i++) {
        Plugin *p = g_plugins[i];
        for (int k = 0; k < p->info.def.n && p->info.ok; k++) {
            if (p->info.def.e[k].menu == PM_PALETTE) cmd_unregister(&p->cmds[k].cmd);
            else menu_unregister(&p->cmds[k].mi);
        }
        free(p);
    }
    g_nplugins = 0;
}

static void plugins_folder(wchar_t *out) { _snwprintf(out, MAX_PATH - 1, L"%ls\\plugins", g_data_dir); out[MAX_PATH - 1] = 0; }

void plugins_load(void)   /* every plugins\<name>\plugin.json (work/plugins_core): its commands and menu items join c3code's */
{
    plugins_unload();
    wchar_t dir[MAX_PATH];
    plugins_folder(dir);
    char *d8 = wide_to_utf8(dir), packdirs[8][1100];
    PluginInfo *ps;
    int n = plugins_scan(d8 ? d8 : "", &ps);
    free(d8);
    int npd = packs_plugin_dirs(packdirs, 8);   /* the team packs' plugins, from their own folders (features/packs.c) */
    for (int k = 0; k < npd; k++) {
        PluginInfo *more;
        int m = plugins_scan(packdirs[k], &more);
        if (m > 0) { ps = realloc(ps, (size_t)(n + m) * sizeof *ps); memcpy(ps + n, more, (size_t)m * sizeof *ps); n += m; }
        free(more);
    }
    for (int i = 0; i < n && g_nplugins < PLUGINS_MAX; i++) {
        Plugin *p = calloc(1, sizeof *p);
        p->info = ps[i];
        g_plugins[g_nplugins++] = p;
        for (int k = 0; p->info.ok && k < p->info.def.n; k++) {
            PluginCmd *pc = &p->cmds[k];
            const PluginEntry *e = &p->info.def.e[k];
            pc->pl = p;
            pc->k = k;
            utf8_to_wbuf(e->title, pc->title, 120);
            utf8_to_wbuf(e->sub[0] ? e->sub : p->info.def.name, pc->sub, 200);
            if (e->menu == PM_PALETTE) {
                pc->cmd = (Command){ .order = 70 + k, .label = pc->title, .sub = pc->sub, .when_ctx = cmd_when, .run_ctx = cmd_run, .ctx = pc };
                cmd_register(&pc->cmd);
            } else {
                MenuId m = e->menu == PM_PROJECT ? MENU_PROJECT : e->menu == PM_TRANSCRIPT ? MENU_TRANSCRIPT : MENU_SETTINGS;
                int order = m == MENU_PROJECT ? 290 : m == MENU_TRANSCRIPT ? 90 : 190;   /* each menu's last group */
                pc->mi = (MenuItem){ .menu = m, .order = order, .label = pc->title, .when_ctx = mi_when, .run_ctx = mi_run, .ctx = pc };
                menu_register(&pc->mi);
            }
        }
    }
    free(ps);
}

static void plugins_report(void)   /* what's loaded, and what isn't and why */
{
    wchar_t dir[MAX_PATH], buf[4000];
    plugins_folder(dir);
    int n = _snwprintf(buf, 3999, L"Plugins live in %ls (a folder each, with a plugin.json).\n\n", dir);
    if (!g_nplugins) n += _snwprintf(buf + n, 3999 - n, L"None yet.");
    for (int i = 0; i < g_nplugins && n < 3800; i++) {
        const PluginInfo *p = &g_plugins[i]->info;
        if (p->ok) n += _snwprintf(buf + n, 3999 - n, L"\x2022 %ls %ls: %d command%ls%ls\n", WT(p->def.name), WT(p->def.version), p->def.n, p->def.n == 1 ? L"" : L"s",
                                   plugin_trusted(g_trusted, p->hash) ? L", trusted" : L"");
        else n += _snwprintf(buf + n, 3999 - n, L"\x2022 %ls: not loaded: %ls\n", WT(p->def.name), WT(p->def.error));
    }
    buf[3999] = 0;
    MessageBoxW(g_hwnd, buf, L"c3code: plugins", MB_ICONINFORMATION | MB_OK);
}

static void plugins_settings_save(cJSON *st) { if (g_trusted) cJSON_AddStringToObject(st, "plugin_trust", g_trusted); }
static void plugins_settings_load(const cJSON *st) { const char *t = jstr(st, "plugin_trust"); free(g_trusted); g_trusted = t ? xstrdup(t) : NULL; }

SETTINGS_HOOK(k_sh_plugins, plugins_settings_save, plugins_settings_load)

/* ---- its commands ---- */

static void cmd_plugins_run(Thread *t) { (void)t; plugins_report(); }
CMD(k_cmd_plugins, 97, L"Plugins\x2026", L"what's loaded from the plugins folder, and anything that isn't", NULL, NULL, NULL, NULL, cmd_plugins_run)
static void cmd_plugins_reload_run(Thread *t) { (void)t; plugins_load(); wcscpy(g_flash, L"Plugins reloaded"); g_flash_tick = GetTickCount(); InvalidateRect(g_hwnd, &g_rc_status, FALSE); }
CMD(k_cmd_plugins_reload, 98, L"Reload plugins", L"read the plugins folder again", NULL, NULL, NULL, NULL, cmd_plugins_reload_run)
static void cmd_plugins_open_run(Thread *t) { (void)t; wchar_t d[MAX_PATH]; plugins_folder(d); CreateDirectoryW(d, NULL); ShellExecuteW(g_hwnd, L"open", d, NULL, NULL, SW_SHOWNORMAL); }
CMD(k_cmd_plugins_open, 99, L"Open the plugins folder", L"a folder per plugin, each with a plugin.json", NULL, NULL, NULL, NULL, cmd_plugins_open_run)
