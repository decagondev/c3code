/* c3code work: a desktop thread published to a team server (see mirror_core.h). */
#include "work/mirror_core.h"
#include "cJSON.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void mirror_pull_clear(MirrorPull *p) { memset(p, 0, sizeof *p); p->answer = -1; }

int mirror_pull_add(MirrorPull *p, int kind, const char *who, const char *text)
{
    if (p->nn >= MIRROR_NOTES) return 0;
    MirrorNote *n = &p->n[p->nn++];
    n->kind = kind;
    snprintf(n->who, sizeof n->who, "%s", who ? who : "");
    snprintf(n->text, sizeof n->text, "%s", text ? text : "");
    return 1;
}

static const char *k_kinds[] = { "comment", "send", "stop" };

char *mirror_pull_json(const MirrorPull *p)
{
    cJSON *o = cJSON_CreateObject(), *a = cJSON_AddArrayToObject(o, "notes");
    for (int i = 0; i < p->nn; i++) {
        cJSON *x = cJSON_CreateObject();
        cJSON_AddStringToObject(x, "kind", k_kinds[p->n[i].kind]);
        cJSON_AddStringToObject(x, "who", p->n[i].who);
        cJSON_AddStringToObject(x, "text", p->n[i].text);
        cJSON_AddItemToArray(a, x);
    }
    if (p->answer >= 0) { cJSON *x = cJSON_AddObjectToObject(o, "answer"); cJSON_AddNumberToObject(x, "choice", p->answer); cJSON_AddStringToObject(x, "who", p->answer_who); }
    if (p->took_who[0]) { cJSON *x = cJSON_AddObjectToObject(o, "takeover"); cJSON_AddStringToObject(x, "who", p->took_who); cJSON_AddNumberToObject(x, "thread", p->took_thread); }
    char *s = cJSON_PrintUnformatted(o);
    cJSON_Delete(o);
    return s;
}

static const char *js(const cJSON *o, const char *k) { const char *v = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(o, k)); return v ? v : ""; }

int mirror_pull_parse(const char *json, MirrorPull *p)
{
    mirror_pull_clear(p);
    cJSON *o = json ? cJSON_Parse(json) : NULL, *x;
    if (!cJSON_IsObject(o)) { cJSON_Delete(o); return 0; }
    cJSON_ArrayForEach(x, cJSON_GetObjectItemCaseSensitive(o, "notes")) {
        const char *k = js(x, "kind");
        int kind = !strcmp(k, "send") ? MN_SEND : !strcmp(k, "stop") ? MN_STOP : MN_COMMENT;
        mirror_pull_add(p, kind, js(x, "who"), js(x, "text"));
    }
    const cJSON *an = cJSON_GetObjectItemCaseSensitive(o, "answer"), *tk = cJSON_GetObjectItemCaseSensitive(o, "takeover");
    if (cJSON_IsObject(an)) {
        int c = (int)cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(an, "choice"));
        p->answer = c >= 0 && c <= 2 ? c : -1;
        snprintf(p->answer_who, sizeof p->answer_who, "%s", js(an, "who"));
    }
    if (cJSON_IsObject(tk)) {
        snprintf(p->took_who, sizeof p->took_who, "%s", js(tk, "who"));
        p->took_thread = (int)cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(tk, "thread"));
    }
    cJSON_Delete(o);
    return 1;
}

char *mirror_note_line(const MirrorNote *n)
{
    size_t cap = strlen(n->text) + 160;
    char *m = malloc(cap);
    const char *who = n->who[0] ? n->who : "A teammate";
    if (n->kind == MN_COMMENT) snprintf(m, cap, "\xF0\x9F\x92\xAC %s commented on the team server: %s", who, n->text);
    else if (n->kind == MN_SEND) snprintf(m, cap, "%s sent this from the team server.", who);
    else snprintf(m, cap, "%s stopped the turn from the team server.", who);
    return m;
}

char *mirror_takeover_prompt(const char *owner, const char *title, const char *markdown)
{
    const char *md = markdown ? markdown : "";
    size_t L = strlen(md), keep = 12000;
    const char *tail = L > keep ? md + L - keep : md;
    size_t cap = strlen(tail) + 600;
    char *m = malloc(cap);
    snprintf(m, cap, "You're continuing a thread %s started on their desktop (\"%.150s\"). The conversation so far%s:\n\n---\n%s\n---\n\n"
                     "Pick up where it left off: check the code first, since this machine's copy of the project may differ from theirs.",
             owner && *owner ? owner : "a teammate", title ? title : "", L > keep ? " (its last part)" : "", tail);
    return m;
}
