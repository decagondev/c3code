/* c3code work: Linear's GraphQL API (see linear_api.h). */
#include <ctype.h>
#include "work/linear_api.h"
#include "platform/platform.h"
#include "cJSON.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *s_(const cJSON *o, const char *k) { const cJSON *v = cJSON_GetObjectItemCaseSensitive(o, k); return cJSON_IsString(v) ? v->valuestring : NULL; }
static const cJSON *o_(const cJSON *o, const char *k) { return cJSON_GetObjectItemCaseSensitive(o, k); }

cJSON *linear_gql(const LinearConn *c, const char *query, cJSON *vars, char *err, size_t errcap)
{
    cJSON *req = cJSON_CreateObject();
    cJSON_AddStringToObject(req, "query", query);
    cJSON_AddItemToObject(req, "variables", vars ? vars : cJSON_CreateObject());
    char *body = cJSON_PrintUnformatted(req);
    cJSON_Delete(req);
    char headers[400];
    snprintf(headers, sizeof headers, "Authorization: %s\nContent-Type: application/json", c->key);   /* a personal key: no "Bearer" */
    int st = 0;
    char *out = pl_https_request("POST", c->url[0] ? c->url : "https://api.linear.app/graphql", headers, body, &st, err, errcap);
    free(body);
    if (!out) return NULL;
    cJSON *j = cJSON_Parse(out);
    free(out);
    const cJSON *errs = o_(j, "errors");
    if (st == 401 || st == 400 || cJSON_GetArraySize(errs) > 0 || !o_(j, "data")) {
        if (err && errcap) snprintf(err, errcap, "%s", st == 401 ? "Linear refused the API key" : s_(cJSON_GetArrayItem(errs, 0), "message") ? s_(cJSON_GetArrayItem(errs, 0), "message") : "Linear didn't answer as expected");
        cJSON_Delete(j);
        return NULL;
    }
    cJSON *data = cJSON_DetachItemFromObjectCaseSensitive(j, "data");
    cJSON_Delete(j);
    return data;
}

int linear_viewer(const LinearConn *c, char *name, size_t cap, char *err, size_t errcap)
{
    cJSON *d = linear_gql(c, "query { viewer { name email } }", NULL, err, errcap);
    const char *n = s_(o_(d, "viewer"), "name");
    if (name && cap) snprintf(name, cap, "%s", n ? n : "");
    int ok = n != NULL;
    cJSON_Delete(d);
    return ok;
}

#define ISSUE_FIELDS "id identifier title description url state { name type } team { key }"

cJSON *linear_issues(const LinearConn *c, const char *team_key, char *err, size_t errcap)
{
    cJSON *vars = cJSON_CreateObject(), *d;
    if (team_key && *team_key) {
        cJSON_AddStringToObject(vars, "k", team_key);
        d = linear_gql(c, "query($k: String!) { issues(first: 50, filter: { team: { key: { eq: $k } }, state: { type: { nin: [\"completed\", \"canceled\"] } } }) { nodes { " ISSUE_FIELDS " } } }", vars, err, errcap);
    } else d = linear_gql(c, "query { viewer { assignedIssues(first: 50, filter: { state: { type: { nin: [\"completed\", \"canceled\"] } } }) { nodes { " ISSUE_FIELDS " } } } }", vars, err, errcap);
    if (!d) return NULL;
    const cJSON *holder = team_key && *team_key ? o_(d, "issues") : o_(o_(d, "viewer"), "assignedIssues");
    cJSON *nodes = cJSON_Duplicate(o_(holder, "nodes"), 1);
    cJSON_Delete(d);
    return nodes ? nodes : cJSON_CreateArray();
}

cJSON *linear_issue(const LinearConn *c, const char *ident, char *err, size_t errcap)
{
    cJSON *vars = cJSON_CreateObject();
    cJSON_AddStringToObject(vars, "id", ident);
    cJSON *d = linear_gql(c, "query($id: String!) { issue(id: $id) { " ISSUE_FIELDS " team { id key states { nodes { id name type } } } "
                             "comments(first: 30) { nodes { body user { name } } } "
                             "children(first: 30) { nodes { identifier title state { type } } } "
                             "inverseRelations(first: 20) { nodes { type issue { identifier state { type } } } } } }", vars, err, errcap);
    if (!d) return NULL;
    cJSON *is = cJSON_DetachItemFromObjectCaseSensitive(d, "issue");
    cJSON_Delete(d);
    if (!cJSON_IsObject(is)) { cJSON_Delete(is); if (err && errcap) snprintf(err, errcap, "no Linear issue %s", ident); return NULL; }
    return is;
}

int linear_move(const LinearConn *c, const char *ident, const char *name, const char *type, char *err, size_t errcap)
{
    cJSON *is = linear_issue(c, ident, err, errcap);
    if (!is) return 0;
    const char *sid = NULL;
    const cJSON *st, *states = o_(o_(o_(is, "team"), "states"), "nodes");
    if (name) cJSON_ArrayForEach(st, states) if (s_(st, "name") && !strcmp(s_(st, "name"), name)) { sid = s_(st, "id"); break; }   /* the named state ("In Review")... */
    if (!sid && type) cJSON_ArrayForEach(st, states) if (s_(st, "type") && !strcmp(s_(st, "type"), type)) { sid = s_(st, "id"); break; }   /* ...else the first of its kind */
    int ok = 0;
    if (sid && s_(is, "id")) {
        cJSON *vars = cJSON_CreateObject();
        cJSON_AddStringToObject(vars, "id", s_(is, "id"));
        cJSON_AddStringToObject(vars, "s", sid);
        cJSON *d = linear_gql(c, "mutation($id: String!, $s: String!) { issueUpdate(id: $id, input: { stateId: $s }) { success } }", vars, err, errcap);
        ok = cJSON_IsTrue(o_(o_(d, "issueUpdate"), "success"));
        cJSON_Delete(d);
    } else if (err && errcap) snprintf(err, errcap, "the team has no \"%s\" state", name ? name : type);
    cJSON_Delete(is);
    return ok;
}

static int issue_mutation(const LinearConn *c, const char *ident, const char *mutation, const char *field, const char *a, const char *b, char *err, size_t errcap)
{
    cJSON *is = linear_issue(c, ident, err, errcap);
    if (!is) return 0;
    cJSON *vars = cJSON_CreateObject();
    cJSON_AddStringToObject(vars, "id", s_(is, "id") ? s_(is, "id") : "");
    cJSON_AddStringToObject(vars, "a", a ? a : "");
    if (b) cJSON_AddStringToObject(vars, "b", b);
    cJSON_Delete(is);
    cJSON *d = linear_gql(c, mutation, vars, err, errcap);
    int ok = cJSON_IsTrue(o_(o_(d, field), "success"));
    cJSON_Delete(d);
    return ok;
}

int linear_attach(const LinearConn *c, const char *ident, const char *url, const char *title, char *err, size_t errcap)
{
    return issue_mutation(c, ident, "mutation($id: String!, $a: String!, $b: String!) { attachmentCreate(input: { issueId: $id, url: $a, title: $b }) { success } }",
                          "attachmentCreate", url, title ? title : url, err, errcap);
}

int linear_comment(const LinearConn *c, const char *ident, const char *body, char *err, size_t errcap)
{
    return issue_mutation(c, ident, "mutation($id: String!, $a: String!) { commentCreate(input: { issueId: $id, body: $a }) { success } }", "commentCreate", body, NULL, err, errcap);
}

char *linear_create(const LinearConn *c, const char *team_key, const char *title, const char *description, char *err, size_t errcap)
{
    cJSON *vars = cJSON_CreateObject();
    cJSON_AddStringToObject(vars, "k", team_key ? team_key : "");
    cJSON *d = linear_gql(c, "query($k: String!) { teams(filter: { key: { eq: $k } }) { nodes { id } } }", vars, err, errcap);
    const char *tid = s_(cJSON_GetArrayItem(o_(o_(d, "teams"), "nodes"), 0), "id");
    char *ident = NULL;
    if (!tid) { if (err && errcap && d) snprintf(err, errcap, "no Linear team with the key %s", team_key ? team_key : ""); }
    else {
        cJSON *v2 = cJSON_CreateObject();
        cJSON_AddStringToObject(v2, "t", tid);
        cJSON_AddStringToObject(v2, "ti", title ? title : "");
        cJSON_AddStringToObject(v2, "d", description ? description : "");
        cJSON *r = linear_gql(c, "mutation($t: String!, $ti: String!, $d: String) { issueCreate(input: { teamId: $t, title: $ti, description: $d }) { success issue { identifier url } } }", v2, err, errcap);
        const char *id = s_(o_(o_(r, "issueCreate"), "issue"), "identifier");
        if (id) ident = strcpy(malloc(strlen(id) + 1), id);
        cJSON_Delete(r);
    }
    cJSON_Delete(d);
    return ident;
}

char *linear_task_text(const cJSON *is)
{
    size_t cap = 8000, len = 0;
    char *m = malloc(cap);
    len = (size_t)snprintf(m, cap, "Work on Linear issue %s: %s\n\n%.4000s\n", s_(is, "identifier") ? s_(is, "identifier") : "", s_(is, "title") ? s_(is, "title") : "",
                           s_(is, "description") ? s_(is, "description") : "");
    const cJSON *cm, *ch;
    int nc = 0;
    cJSON_ArrayForEach(ch, o_(o_(is, "children"), "nodes")) {   /* sub-issues: a checklist */
        if (nc++ == 0 && len < cap) len += (size_t)snprintf(m + len, cap - len, "\nIts sub-issues:\n");
        const char *ty = s_(o_(ch, "state"), "type");
        if (len < cap) len += (size_t)snprintf(m + len, cap - len, "- [%c] %s: %s\n", ty && !strcmp(ty, "completed") ? 'x' : ' ', s_(ch, "identifier") ? s_(ch, "identifier") : "", s_(ch, "title") ? s_(ch, "title") : "");
    }
    int n = 0;
    cJSON_ArrayForEach(cm, o_(o_(is, "comments"), "nodes")) {
        if (n++ == 0 && len < cap) len += (size_t)snprintf(m + len, cap - len, "\nComments on the issue:\n");
        if (len < cap) len += (size_t)snprintf(m + len, cap - len, "- %s: %.400s\n", s_(o_(cm, "user"), "name") ? s_(o_(cm, "user"), "name") : "someone", s_(cm, "body") ? s_(cm, "body") : "");
    }
    if (len < cap) snprintf(m + len, cap - len, "\nWhen you commit, put %s in the commit message (and the pull request's title), so Linear links the work to the issue. Add or update a test.",
                            s_(is, "identifier") ? s_(is, "identifier") : "the issue id");
    return m;
}

int linear_blockers(const cJSON *is, char ids[][24], int max)
{
    int n = 0;
    const cJSON *r;
    cJSON_ArrayForEach(r, o_(o_(is, "inverseRelations"), "nodes")) {
        if (n >= max || !s_(r, "type") || strcmp(s_(r, "type"), "blocks")) continue;
        const char *ty = s_(o_(o_(r, "issue"), "state"), "type"), *id = s_(o_(r, "issue"), "identifier");
        if (id && !(ty && (!strcmp(ty, "completed") || !strcmp(ty, "canceled")))) snprintf(ids[n++], 24, "%s", id);
    }
    return n;
}

char *linear_done_comment(const char *branch, const char *reply)   /* the desktop's words, c3code-server's too (roadmap 119) */
{
    size_t cap = 1400 + (branch ? strlen(branch) : 0);
    char *m = malloc(cap);
    if (!m) return NULL;
    snprintf(m, cap, "Done in c3code%s%s.\n\n%.1200s", branch && *branch ? " on branch " : "", branch && *branch ? branch : "", reply ? reply : "");
    return m;
}

char *linear_spec_add_children(const char *md, const cJSON *issue, int *added)   /* (roadmap 122: the desktop's and c3code-server's) */
{
    const cJSON *nodes = cJSON_GetObjectItemCaseSensitive(cJSON_GetObjectItemCaseSensitive(issue, "children"), "nodes"), *ch;
    size_t cap = (md ? strlen(md) : 0) + 64;
    cJSON_ArrayForEach(ch, nodes) { const char *ti = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(ch, "title")); cap += 80 + (ti ? strlen(ti) : 0); }
    char *out = malloc(cap);
    if (!out) return NULL;
    size_t len = (size_t)snprintf(out, cap, "%s", md ? md : "# Spec\n\n## Requirements\n");
    if (len && out[len - 1] != '\n' && len + 1 < cap) out[len++] = '\n', out[len] = 0;
    int n = 0;
    cJSON_ArrayForEach(ch, nodes) {
        const char *id = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(ch, "identifier")), *ti = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(ch, "title"));
        if (!id || (md && strstr(md, id))) continue;   /* there already */
        const char *ty = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(cJSON_GetObjectItemCaseSensitive(ch, "state"), "type"));
        len += (size_t)snprintf(out + len, cap - len, "- [%c] %s: %s\n", ty && !strcmp(ty, "completed") ? 'x' : ' ', id, ti ? ti : "");
        n++;
    }
    if (added) *added = n;
    return out;
}

int linear_spec_item_from_linear(const char *item)   /* (roadmap 122) */
{
    const char *c = item;
    if (!c || !isupper((unsigned char)*c)) return 0;
    while (isupper((unsigned char)*c) || isdigit((unsigned char)*c)) c++;
    if (*c++ != '-' || !isdigit((unsigned char)*c)) return 0;
    while (isdigit((unsigned char)*c)) c++;
    return *c == ':' && c[1] == ' ';
}
