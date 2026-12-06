/* c3code work: Linear's GraphQL API, with a personal API key. Portable C (cJSON, platform's pl_https_request).
 * Calls block: run them on a background thread. */
#ifndef C3_LINEAR_API_H
#define C3_LINEAR_API_H
#include <stddef.h>
typedef struct cJSON cJSON;

typedef struct { char key[200]; char url[300]; } LinearConn;   /* url: https://api.linear.app/graphql unless overridden */

cJSON *linear_gql(const LinearConn *c, const char *query, cJSON *vars, char *err, size_t errcap);   /* its "data" (new), or NULL */
int linear_viewer(const LinearConn *c, char *name, size_t cap, char *err, size_t errcap);          /* 1: the key works */
cJSON *linear_issues(const LinearConn *c, const char *team_key, char *err, size_t errcap);          /* open issues: yours, or a team's */
cJSON *linear_issue(const LinearConn *c, const char *ident, char *err, size_t errcap);              /* one, with its comments and team states */
int linear_move(const LinearConn *c, const char *ident, const char *state_name, const char *state_type, char *err, size_t errcap);
int linear_attach(const LinearConn *c, const char *ident, const char *url, const char *title, char *err, size_t errcap);
int linear_comment(const LinearConn *c, const char *ident, const char *body, char *err, size_t errcap);
char *linear_create(const LinearConn *c, const char *team_key, const char *title, const char *description, char *err, size_t errcap);   /* its identifier */
char *linear_task_text(const cJSON *issue);
/* The comment on an issue marked Done (a new string): "Done in c3code on branch <b>." and what the last answer said. */
char *linear_done_comment(const char *branch, const char *reply);
/* The issues blocking this one that aren't done yet ("blocks" relations pointing at it): up to max identifiers. */
int linear_blockers(const cJSON *issue, char ids[][24], int max);   /* a task for an agent: the issue, its description and comments (new string) */
#endif
