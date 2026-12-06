/* c3code work: a definition of done: the checks that make a turn "done" (tests, lint, types, build...), kept in the
 * repository as .c3code/done.json so a team shares them. Load, run, summarise, and a report to hand the agent.
 * Portable C (cJSON, the platform's pl_run). */
#ifndef C3_DONE_CHECKS_H
#define C3_DONE_CHECKS_H

#define DONE_MAX 12
typedef struct { char name[48], run[600]; int timeout_s; } DoneCheck;
typedef struct { DoneCheck c[DONE_MAX]; int n, fix_rounds; char error[200]; } DoneDef;
typedef struct { int code, ran; double secs; char *tail; } DoneResult;   /* code 0: passed; tail: the output's last lines */

/* {"checks": [{"name": "tests", "run": "npm test", "timeout": 600}], "fix_rounds": 2}. 1 if usable; else 0 and d->error. */
int done_parse(const char *json, DoneDef *d);
/* <repository>/.c3code/done.json: 1 found and usable, 0 there isn't one, -1 it's there but wrong (d->error says why). */
int done_load(const char *folder, DoneDef *d);
/* Run every check in folder; shell_fmt wraps each command for the platform ("%s" on POSIX; Windows: cmd.exe /c "%s").
 * r has d->n results; returns how many failed. */
int done_run(const char *folder, const DoneDef *d, const char *shell_fmt, DoneResult *r);
char *done_summary(const DoneDef *d, const DoneResult *r);   /* "✓ tests 4.2s · ✗ types (exit 2)" (a new string) */
char *done_report(const DoneDef *d, const DoneResult *r);    /* for the agent: what failed, with output (a new string) */
void done_results_free(DoneResult *r, int n);
/* A project's test command as the one check, where the repository has no definition (roadmap 113: the desktop's and
 * c3code-server's); and its result as it has always been said: "Tests passed (npm test, 4.2s)", or "Tests failed (npm
 * test, exit 1, 4.2s):" and the output's last lines (a new string). */
void done_from_command(DoneDef *d, const char *cmd);
char *done_command_words(const DoneDef *d, const DoneResult *r);

#endif
