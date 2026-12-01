/* c3code work: shared threads (see share_core.h). */
#include "work/share_core.h"
#include "cJSON.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

static const char *k_names[SH_COUNT] = { "private", "watch", "comment", "approve", "control" };
static const char *k_words[SH_COUNT] = { "only you", "the team can watch", "the team can watch and comment",
                                         "the team can watch, comment and answer approvals", "the team can do everything but share it: send, stop, commit" };

const char *share_level_name(int l) { return l >= 0 && l < SH_COUNT ? k_names[l] : ""; }
const char *share_level_words(int l) { return l >= 0 && l < SH_COUNT ? k_words[l] : ""; }
int share_level_parse(const char *s) { for (int i = 0; s && i < SH_COUNT; i++) if (!strcasecmp(s, k_names[i])) return i; return -1; }

int share_allows(int level, int owner, int admin, int action, const char **why)
{
    static const char *dummy;
    if (!why) why = &dummy;
    *why = NULL;
    if (owner || admin) return 1;   /* theirs, or the server's owner */
    if (action == SA_MANAGE) { *why = "Only the thread's owner can share, rename, archive or delete it, or forget a rule its agent keeps."; return 0; }
    int need = action == SA_READ ? SH_WATCH : action == SA_COMMENT ? SH_COMMENT : action == SA_APPROVE ? SH_APPROVE : SH_CONTROL;
    if (level >= need) return 1;
    *why = level == SH_PRIVATE ? "That thread isn't shared with you."
         : action == SA_COMMENT ? "This thread is shared to watch: its owner hasn't allowed comments."
         : action == SA_APPROVE ? "Its owner hasn't allowed the team to answer approvals on this thread."
         : "Its owner hasn't given the team control of this thread (sending, stopping, committing).";
    return 0;
}

int share_visible(int level, int owner, int admin) { return owner || admin || level >= SH_WATCH; }

int person_name_ok(const char *name, const char **why)
{
    size_t n = name ? strlen(name) : 0;
    if (!n || n > 39) { *why = "A name, please: 1 to 39 characters."; return 0; }
    for (size_t i = 0; i < n; i++) {
        unsigned char c = (unsigned char)name[i];
        if (!(isalnum(c) || c == ' ' || c == '.' || c == '_' || c == '-' || c >= 0x80)) { *why = "Letters, digits, spaces, dots, dashes and underscores only."; return 0; }
    }
    if (name[0] == ' ' || name[n - 1] == ' ') { *why = "No spaces at the start or the end."; return 0; }
    return 1;
}

static int eq_ct(const char *a, const char *b)   /* the same length and bytes, in the same time whatever they hold */
{
    size_t la = strlen(a), lb = strlen(b);
    unsigned d = (unsigned)(la ^ lb);
    for (size_t i = 0; i < la && i < lb; i++) d |= (unsigned)(a[i] ^ b[i]);
    return d == 0 && la > 0;
}

int people_find(const Person *ps, int n, const char *token)
{
    int found = -1;
    for (int i = 0; token && i < n; i++) if (eq_ct(ps[i].token, token)) found = i;   /* every one compared */
    return found;
}

int people_by_name(const Person *ps, int n, const char *name)
{
    for (int i = 0; name && i < n; i++) if (!strcasecmp(ps[i].name, name)) return i;
    return -1;
}

char *people_json(const Person *ps, int n)
{
    cJSON *a = cJSON_CreateArray();
    for (int i = 0; i < n; i++) {
        cJSON *o = cJSON_CreateObject();
        cJSON_AddStringToObject(o, "name", ps[i].name);
        cJSON_AddStringToObject(o, "token", ps[i].token);
        cJSON_AddItemToArray(a, o);
    }
    char *s = cJSON_Print(a);
    cJSON_Delete(a);
    return s;
}

int people_parse(const char *json, Person *ps, int max)
{
    cJSON *a = json ? cJSON_Parse(json) : NULL, *o;
    int n = 0;
    cJSON_ArrayForEach(o, a) {
        const char *nm = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(o, "name")), *tk = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(o, "token"));
        if (n < max && nm && tk && strlen(tk) >= 16) { snprintf(ps[n].name, sizeof ps[n].name, "%s", nm); snprintf(ps[n].token, sizeof ps[n].token, "%s", tk); n++; }
    }
    cJSON_Delete(a);
    return n;
}

int people_add(Person *ps, int *n, int max, const char *name, const unsigned char rnd[16], const char **why)
{
    if (!person_name_ok(name, why)) return -1;
    if (people_by_name(ps, *n, name) >= 0) { *why = "Someone has that name already."; return -1; }
    if (*n >= max) { *why = "The server has as many people as it can hold."; return -1; }
    Person *p = &ps[*n];
    snprintf(p->name, sizeof p->name, "%s", name);
    for (int i = 0; i < 16; i++) snprintf(p->token + i * 2, 3, "%02x", rnd[i]);
    return (*n)++;
}

int people_remove(Person *ps, int *n, const char *name)
{
    int i = people_by_name(ps, *n, name);
    if (i < 0) return 0;
    memmove(&ps[i], &ps[i + 1], (size_t)(*n - i - 1) * sizeof *ps);
    (*n)--;
    return 1;
}
