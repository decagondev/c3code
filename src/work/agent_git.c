/* c3code work: what Claude Code did to the repository (roadmap 91). See agent_git.h. */
#include "work/agent_git.h"
#include "cJSON.h"
#include <stdio.h>
#include <string.h>

static const char *s_(const cJSON *o, const char *k) { const cJSON *v = cJSON_GetObjectItemCaseSensitive(o, k); return cJSON_IsString(v) && *v->valuestring ? v->valuestring : NULL; }

static void sh7(const char *sha, char *out, size_t cap) { snprintf(out, cap, "%.7s", sha ? sha : ""); }   /* (a short id, as git shows it) */

int ag_words(const cJSON *op, char *out, size_t cap)
{
    char part[4][400];
    int np = 0, what = 0;
    out[0] = 0;
    if (!cJSON_IsObject(op)) return 0;
    const cJSON *c = cJSON_GetObjectItemCaseSensitive(op, "commit"), *p = cJSON_GetObjectItemCaseSensitive(op, "push"),
                *b = cJSON_GetObjectItemCaseSensitive(op, "branch"), *pr = cJSON_GetObjectItemCaseSensitive(op, "pr");
    if (cJSON_IsObject(c) && s_(c, "sha")) {
        char id[16], on[140] = "";
        const char *k = s_(c, "kind"), *br = s_(c, "branch");
        sh7(s_(c, "sha"), id, sizeof id);
        if (br) snprintf(on, sizeof on, " on %.120s", br);
        if (k && !strcmp(k, "amended")) snprintf(part[np++], sizeof part[0], "amended its last commit%s (now %s)", on, id);
        else if (k && !strcmp(k, "cherry-picked")) snprintf(part[np++], sizeof part[0], "cherry-picked a commit as %s%s", id, on);
        else snprintf(part[np++], sizeof part[0], "committed %s%s", id, on);
        what |= AG_COMMIT;
    }
    if (cJSON_IsObject(p)) {
        const char *br = s_(p, "branch");
        if (br) snprintf(part[np++], sizeof part[0], "pushed %.120s", br);
        else snprintf(part[np++], sizeof part[0], "pushed");
        what |= AG_PUSH;
    }
    if (cJSON_IsObject(b) && s_(b, "ref")) {
        const char *a = s_(b, "action");
        snprintf(part[np++], sizeof part[0], a && !strcmp(a, "rebased") ? "rebased onto %.120s" : "merged %.120s", s_(b, "ref"));
        what |= AG_BRANCH;
    }
    const cJSON *num = cJSON_GetObjectItemCaseSensitive(pr, "number"), *chg = cJSON_GetObjectItemCaseSensitive(pr, "changed");
    if (cJSON_IsObject(pr) && cJSON_IsNumber(num) && !cJSON_IsFalse(chg)) {   /* (changed false: gh had nothing to do) */
        static const struct { const char *a, *w; } m[] = {
            { "created", "opened pull request #%d" }, { "edited", "edited pull request #%d" }, { "merged", "merged pull request #%d" },
            { "commented", "commented on pull request #%d" }, { "closed", "closed pull request #%d" }, { "reopened", "reopened pull request #%d" },
            { "ready", "marked pull request #%d ready for review" }, { "draft", "made pull request #%d a draft" },
            { "auto-merge-enabled", "turned on auto-merge for pull request #%d" }, { "auto-merge-disabled", "turned off auto-merge for pull request #%d" },
        };
        const char *a = s_(pr, "action"), *fmt = "worked on pull request #%d", *url = s_(pr, "url");
        for (size_t i = 0; a && i < sizeof m / sizeof m[0]; i++) if (!strcmp(a, m[i].a)) { fmt = m[i].w; break; }
        size_t L = (size_t)snprintf(part[np], sizeof part[0], fmt, num->valueint);
        if (url && L < sizeof part[0]) snprintf(part[np] + L, sizeof part[0] - L, " (%.300s)", url);
        np++;
        what |= AG_PR;
    }
    if (!np) return 0;
    size_t L = (size_t)snprintf(out, cap, "Claude Code ");
    for (int i = 0; i < np && L < cap; i++)
        L += (size_t)snprintf(out + L, cap - L, "%s%s", i == 0 ? "" : i == np - 1 ? " and " : ", ", part[i]);
    if (L + 1 < cap) { out[L] = '.'; out[L + 1] = 0; }
    return what;
}

int ag_vcs(const cJSON *msg, char *kind, size_t kcap, char *branch, size_t bcap)
{
    const char *t = s_(msg, "type"), *st = s_(msg, "subtype");
    if (kcap) kind[0] = 0;
    if (bcap) branch[0] = 0;
    if (!t || !st || strcmp(t, "system") || strcmp(st, "vcs_state_changed")) return 0;
    snprintf(kind, kcap, "%s", s_(msg, "kind") ? s_(msg, "kind") : "change");
    snprintf(branch, bcap, "%s", s_(msg, "branch") ? s_(msg, "branch") : "");
    return 1;
}
