/* c3code work: a thread's other repositories (roadmap 101). See extra_repos.h. */
#include "work/extra_repos.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int repos_count(const char *dirs)
{
    int n = 0;
    for (const char *p = dirs; p && *p; ) {
        const char *e = strchr(p, '\n');
        size_t L = e ? (size_t)(e - p) : strlen(p);
        if (L) n++;
        p = e ? e + 1 : p + L;
    }
    return n;
}

static int same_dir(const char *a, size_t al, const char *b)
{
    size_t bl = strlen(b);
    while (al > 1 && (a[al - 1] == '/' || a[al - 1] == '\\')) al--;   /* a trailing separator is the same folder */
    while (bl > 1 && (b[bl - 1] == '/' || b[bl - 1] == '\\')) bl--;
    return al == bl && !strncmp(a, b, al);
}

int repos_has(const char *dirs, const char *dir)
{
    if (!dir || !*dir) return 0;
    for (const char *p = dirs; p && *p; ) {
        const char *e = strchr(p, '\n');
        size_t L = e ? (size_t)(e - p) : strlen(p);
        if (L && same_dir(p, L, dir)) return 1;
        p = e ? e + 1 : p + L;
    }
    return 0;
}

int repos_add(char *dirs, size_t cap, const char *folder, const char *dir, char *why, size_t wcap)
{
    if (wcap) why[0] = 0;
    if (!dir || !*dir || strchr(dir, '\n')) { snprintf(why, wcap, "Which folder? Give its full path."); return 0; }
    if (folder && same_dir(folder, strlen(folder), dir)) { snprintf(why, wcap, "That's this thread's own folder."); return 0; }
    if (repos_has(dirs, dir)) { snprintf(why, wcap, "This thread works in %s already.", dir); return 0; }
    if (repos_count(dirs) >= REPOS_MAX) { snprintf(why, wcap, "A thread can work in up to four other repositories."); return 0; }
    size_t L = strlen(dirs);
    if (L + strlen(dir) + 2 > cap) { snprintf(why, wcap, "That path is too long."); return 0; }
    snprintf(dirs + L, cap - L, "%s%s", L ? "\n" : "", dir);
    return 1;
}

int repos_remove(char *dirs, size_t cap, const char *dir)
{
    char *out = calloc(1, cap ? cap : 1);
    int gone = 0;
    if (!out) return 0;
    for (const char *p = dirs; p && *p; ) {
        const char *e = strchr(p, '\n');
        size_t L = e ? (size_t)(e - p) : strlen(p);
        if (L && !gone && same_dir(p, L, dir)) gone = 1;
        else if (L) { size_t o = strlen(out); snprintf(out + o, cap - o, "%s%.*s", o ? "\n" : "", (int)L, p); }
        p = e ? e + 1 : p + L;
    }
    if (gone) snprintf(dirs, cap, "%s", out);
    free(out);
    return gone;
}

int repos_need_restart(const char *agent) { return agent && (!strcmp(agent, "claude") || !strcmp(agent, "codex")); }

void repos_said(int added, const char *dir, const char *agent, int running, char *out, size_t cap)
{
    const char *who = agent && !strcmp(agent, "codex") ? "Codex" : "Claude";
    if (!added) { snprintf(out, cap, "This thread no longer works in %s.", dir); return; }
    if (running && repos_need_restart(agent)) snprintf(out, cap, "This thread also works in %s (%s picks it up with your next message).", dir, who);
    else snprintf(out, cap, "This thread also works in %s.", dir);
}

char *repos_first_note(const char *dirs, const char *text)
{
    if (!repos_count(dirs) || !text) return NULL;
    size_t n = strlen(dirs) * 2 + strlen(text) + 200, at;
    char *s = malloc(n);
    if (!s) return NULL;
    at = (size_t)snprintf(s, n, "This task also involves these other repositories; use their full paths:\n");   /* (the desktop's words) */
    for (const char *p = dirs; *p; ) {
        const char *e = strchr(p, '\n');
        size_t L = e ? (size_t)(e - p) : strlen(p);
        if (L) at += (size_t)snprintf(s + at, n - at, "- %.*s\n", (int)L, p);
        p = e ? e + 1 : p + L;
    }
    snprintf(s + at, n - at, "\n%s", text);
    return s;
}
