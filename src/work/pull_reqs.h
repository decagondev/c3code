/* c3code work: other people's pull requests (roadmap 107), as the desktop reads them (features/pull_requests): `gh pr
 * list --json number,title,author,headRefName,isDraft,reviewDecision,url` into rows; a pull request's review comments
 * (`gh pr view N --json number,title,body,url,comments,reviews`, and its comments on lines from `gh api
 * repos/{owner}/{repo}/pulls/N/comments`) as numbered tasks; the review and address requests in the desktop's words.
 * Portable C. */
#ifndef C3_PULL_REQS_H
#define C3_PULL_REQS_H

typedef struct { int number, draft; char title[200], author[60], branch[120], decision[32], url[200]; } PrRow;

/* gh's list into rows, up to max: how many; -1 when it isn't a list (gh's words are what's said). */
int pr_parse_list(const char *gh_out, PrRow *out, int max);
/* A review decision in words: "approved", "changes requested", "review required", "" (none). */
const char *pr_decision_words(const char *decision);
/* A pull request's review comments as numbered tasks, one a line ("1. ana (review): ...", "2. src/a.c, line 4 (bo):
 * ..."), malloc'd; NULL when there are none. *n: how many. */
char *pr_tasks(const char *view_json, const char *lines_json, int *n);
/* What the agent is asked (malloc'd), in the desktop's words. */
char *pr_review_request(int number, const char *title, const char *author);
char *pr_address_request(int number, const char *title, const char *tasks);

#endif
