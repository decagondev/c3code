/* c3code work: plugins (see plugins_core.h). */
#include "work/plugins_core.h"
#include "platform/platform.h"
#include "core/sha256.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int by_name(const void *a, const void *b) { return strcmp(((const PluginInfo *)a)->def.name, ((const PluginInfo *)b)->def.name); }

int plugins_scan(const char *folder, PluginInfo **out)
{
    *out = NULL;
    pl_make_dir(folder);
    char **names;
    int n = pl_list_dir(folder, 1, &names), k = 0;
    if (n <= 0) { free(names); return 0; }
    *out = calloc((size_t)(n < PLUGINS_MAX ? n : PLUGINS_MAX), sizeof **out);
    for (int i = 0; i < n; i++) {
        if (k < PLUGINS_MAX && names[i][0] != '.') {
            PluginInfo *p = &(*out)[k];
            char mf[1200];
            snprintf(p->dir, sizeof p->dir, "%s%c%s", folder, pl_sep(), names[i]);
            snprintf(mf, sizeof mf, "%s%cplugin.json", p->dir, pl_sep());
            size_t len = 0;
            char *json = pl_read_file(mf, &len);
            if (json) {
                sha256_hex(json, len, p->hash);
                p->ok = plugin_parse(json, &p->def);
                if (!p->def.name[0]) snprintf(p->def.name, sizeof p->def.name, "%s", names[i]);
                free(json);
                k++;
            }
        }
        free(names[i]);
    }
    free(names);
    qsort(*out, (size_t)k, sizeof **out, by_name);
    return k;
}

int plugin_trusted(const char *trust, const char *hash) { return trust && hash && *hash && strstr(trust, hash) != NULL; }

char *plugin_trust_add(const char *trust, const char *hash)
{
    size_t n = (trust ? strlen(trust) : 0) + strlen(hash) + 2;
    char *t = malloc(n);
    snprintf(t, n, "%s%s%s", trust ? trust : "", trust && *trust ? "\n" : "", hash);
    return t;
}

void plugin_question(const PluginInfo *p, int k, const char *where, char *out, size_t cap)
{
    snprintf(out, cap, "Run the plugin \xE2\x80\x9C%s\xE2\x80\x9D? It runs this on %s:\n\n%s\n\nin %s\n\nOnly run plugins you trust. "
                       "c3code won't ask again unless the plugin changes.", p->def.name, where, k >= 0 && k < p->def.n ? p->def.e[k].run : "", p->dir);
}

static char *kv(const char *k, const char *v)
{
    size_t n = strlen(k) + strlen(v) + 2;
    char *s = malloc(n);
    snprintf(s, n, "%s=%s", k, v);
    for (char *c = s; *c; c++) if (*c == '\n' || *c == '\r') *c = ' ';   /* one line each */
    return s;
}

char *plugin_run(const PluginInfo *p, int k, const PluginCtx *c, int *code, int *ran)
{
    char *env[8];
    int n = 0;
    if (c && c->data_dir) env[n++] = kv("C3_DATA_DIR", c->data_dir);
    if (c && c->folder) env[n++] = kv("C3_THREAD_FOLDER", c->folder);
    if (c && c->title) env[n++] = kv("C3_THREAD_TITLE", c->title);
    if (c && c->agent) env[n++] = kv("C3_AGENT", c->agent);
    if (c && c->project) env[n++] = kv("C3_PROJECT_FOLDER", c->project);
    if (c && c->message) { char cut[2000]; snprintf(cut, sizeof cut, "%s", c->message); env[n++] = kv("C3_MESSAGE", cut); }
    env[n] = NULL;
    *code = -1;
    char *o = k >= 0 && k < p->def.n ? pl_run_shell(p->def.e[k].run, p->dir, (const char *const *)env, 1u << 20, 120000, code) : NULL;
    *ran = o != NULL;
    for (int i = 0; i < n; i++) free(env[i]);
    return o;
}

int plugin_result(const char *title, int output, int ran, int code, const char *out, int has_thread, char **text)
{
    size_t L = out ? strlen(out) : 0;
    while (L && (out[L - 1] == '\n' || out[L - 1] == '\r' || out[L - 1] == ' ')) L--;
    size_t cap = L + 300;
    char *m = malloc(cap);
    *text = m;
    if (!ran) { snprintf(m, cap, "The plugin command \"%s\" didn't start.", title); return PR_ERROR; }
    if (code != 0) { snprintf(m, cap, "The plugin command \"%s\" failed (exit code %d):\n%.*s", title, code, (int)L, out); return PR_ERROR; }
    if (output == PO_SEND && has_thread && L) { snprintf(m, cap, "%.*s", (int)L, out); return PR_SEND; }
    if (output == PO_COMPOSER && L) { snprintf(m, cap, "%.*s", (int)L, out); return PR_COMPOSER; }
    if (output == PO_NOTIFY || !has_thread) { snprintf(m, cap, "%.*s", (int)(L ? L : 5), L ? out : "Done."); return PR_NOTIFY; }
    snprintf(m, cap, "%s:\n%.*s", title, (int)(L ? L : 11), L ? out : "(no output)");
    return PR_INFO;
}
