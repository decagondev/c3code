/* c3code work: Claude Code's own model list (roadmap 68). See claude_models.h. */
#include "work/claude_models.h"
#include "cJSON.h"
#include <stdio.h>
#include <string.h>

static const char *js(const cJSON *o, const char *k) { return cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(o, k)); }

static void one(const cJSON *x, ClModel *m)
{
    memset(m, 0, sizeof *m);
    snprintf(m->value, sizeof m->value, "%s", js(x, "value"));
    snprintf(m->name, sizeof m->name, "%s", js(x, "displayName") && *js(x, "displayName") ? js(x, "displayName") : js(x, "value"));
    snprintf(m->desc, sizeof m->desc, "%s", js(x, "description") ? js(x, "description") : "");
    for (char *c = m->desc; *c; c++) if (*c == '\n' || *c == '\r' || *c == '\t') *c = ' ';
    const cJSON *lv = cJSON_GetObjectItemCaseSensitive(x, "supportedEffortLevels"), *e;
    const cJSON *se = cJSON_GetObjectItemCaseSensitive(x, "supportsEffort");
    if (cJSON_IsArray(lv)) {
        m->effort_known = 1;
        cJSON_ArrayForEach(e, lv) if (cJSON_IsString(e) && m->neff < CM_MAX_EFF) snprintf(m->eff[m->neff++], sizeof m->eff[0], "%s", e->valuestring);
    } else if (cJSON_IsFalse(se)) m->effort_known = 1;   /* (no effort levels at all) */
}

int cm_parse(const char *models_json, ClModel *out, int max, ClModel *def)
{
    cJSON *a = models_json ? cJSON_Parse(models_json) : NULL, *x;
    int n = 0;
    if (def) memset(def, 0, sizeof *def);
    cJSON_ArrayForEach(x, a) {
        const char *v = js(x, "value");
        if (!v || !*v) continue;
        if (!strcmp(v, "default")) { if (def) one(x, def); continue; }
        if (n < max) one(x, &out[n++]);
    }
    cJSON_Delete(a);
    return n;
}

const ClModel *cm_find(const ClModel *list, int n, const ClModel *def, const char *value)
{
    if (!value || !*value || !strcmp(value, "default")) return def && def->value[0] ? def : NULL;
    for (int i = 0; i < n; i++) if (!strcmp(list[i].value, value)) return &list[i];
    return NULL;
}

int cm_takes_effort(const ClModel *m, const char *effort)
{
    if (!effort || !*effort || !m || !m->effort_known) return 1;
    for (int i = 0; i < m->neff; i++) if (!strcmp(m->eff[i], effort)) return 1;
    return 0;
}
