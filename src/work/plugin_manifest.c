/* c3code work: a plugin's manifest (see plugin_manifest.h). */
#include "work/plugin_manifest.h"
#include "cJSON.h"
#include <stdio.h>
#include <string.h>

static const char *str(const cJSON *o, const char *k) { const cJSON *v = cJSON_GetObjectItemCaseSensitive(o, k); return cJSON_IsString(v) ? v->valuestring : NULL; }

static int one_line(const char *s) { for (; s && *s; s++) if (*s == '\n' || *s == '\r') return 0; return 1; }

static int entry(const cJSON *o, int menu, PluginEntry *e, char *err, size_t ecap)
{
    const char *t = str(o, "title"), *r = str(o, "run"), *dest = str(o, "output"), *w = str(o, "when");
    if (!t || !*t || !r || !*r) { snprintf(err, ecap, "every command needs a title and a run line"); return 0; }
    if (!one_line(t) || !one_line(r)) { snprintf(err, ecap, "\"%.40s\": title and run must be one line each", t); return 0; }
    snprintf(e->title, sizeof e->title, "%s", t);
    snprintf(e->sub, sizeof e->sub, "%s", str(o, "subtitle") ? str(o, "subtitle") : "");
    snprintf(e->run, sizeof e->run, "%s", r);
    e->output = !dest || !strcmp(dest, "info") ? PO_INFO : !strcmp(dest, "send") ? PO_SEND : !strcmp(dest, "composer") ? PO_COMPOSER : !strcmp(dest, "notify") ? PO_NOTIFY : -1;
    if (e->output < 0) { snprintf(err, ecap, "\"%.40s\": output is info, send, composer or notify", t); return 0; }
    e->when = !w || !strcmp(w, "always") ? PW_ALWAYS : !strcmp(w, "thread") ? PW_THREAD : !strcmp(w, "git") ? PW_GIT : -1;
    if (e->when < 0) { snprintf(err, ecap, "\"%.40s\": when is always, thread or git", t); return 0; }
    e->menu = menu;
    return 1;
}

int plugin_parse(const char *json, PluginDef *p)
{
    memset(p, 0, sizeof *p);
    cJSON *j = json ? cJSON_Parse(json) : NULL;
    if (!j) { snprintf(p->error, sizeof p->error, "plugin.json isn't valid JSON"); return 0; }
    const char *name = str(j, "name");
    int ok = 1;
    if (!name || !*name || !one_line(name)) { snprintf(p->error, sizeof p->error, "plugin.json needs a name"); ok = 0; }
    else {
        snprintf(p->name, sizeof p->name, "%s", name);
        snprintf(p->version, sizeof p->version, "%s", str(j, "version") ? str(j, "version") : "");
        const cJSON *c;
        cJSON_ArrayForEach(c, cJSON_GetObjectItemCaseSensitive(j, "commands")) {
            if (p->n >= PLUGIN_MAX_ENTRIES) { snprintf(p->error, sizeof p->error, "at most %d commands", PLUGIN_MAX_ENTRIES); ok = 0; break; }
            if (!entry(c, PM_PALETTE, &p->e[p->n], p->error, sizeof p->error)) { ok = 0; break; }
            p->n++;
        }
        const cJSON *menu = cJSON_GetObjectItemCaseSensitive(j, "menu");
        if (!ok) menu = NULL;
        cJSON_ArrayForEach(c, menu) {
            const char *m = str(c, "menu");
            int mk = m && !strcmp(m, "project") ? PM_PROJECT : m && !strcmp(m, "transcript") ? PM_TRANSCRIPT : m && !strcmp(m, "settings") ? PM_SETTINGS : -1;
            if (mk < 0) { snprintf(p->error, sizeof p->error, "a menu item's menu is project, transcript or settings"); ok = 0; break; }
            if (p->n >= PLUGIN_MAX_ENTRIES) { snprintf(p->error, sizeof p->error, "at most %d commands", PLUGIN_MAX_ENTRIES); ok = 0; break; }
            if (!entry(c, mk, &p->e[p->n], p->error, sizeof p->error)) { ok = 0; break; }
            p->n++;
        }
        if (ok && !p->n) { snprintf(p->error, sizeof p->error, "it has no commands or menu items"); ok = 0; }
    }
    cJSON_Delete(j);
    return ok;
}
