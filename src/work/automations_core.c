/* c3code work: scheduled automations (see automations_core.h). */
#define _XOPEN_SOURCE 700
#include "work/automations_core.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

const char *const automations_defaults =
    "# c3code automations\n\n"
    "Each automation is a \"## name\" section: settings (one per line) until a line with ---, then the prompt.\n"
    "Settings: folder (the project), agent (claude, codex, grok, opencode, cursor), schedule (daily 09:00, weekdays 09:00,\n"
    "every 2h, every 30m), recipe (use a recipe's prompt instead), enabled (yes/no).\n"
    "If there's nothing worth your attention, the agent replies NOTHING_TO_REPORT and the thread is archived.\n\n"
    "## Morning issue triage (example)\nfolder: C:\\\\path\\\\to\\\\project\nagent: claude\nschedule: weekdays 09:00\nenabled: no\n---\n"
    "Look at the open GitHub issues (gh issue list) and the last day's commits. Summarise what needs attention today, most urgent first.\n";

static void put(char **b, size_t *l, size_t *c, const char *s, size_t n)
{
    if (*l + n + 1 > *c) { *c = (*l + n + 1) * 2; *b = realloc(*b, *c); }
    memcpy(*b + *l, s, n);
    *l += n;
    (*b)[*l] = 0;
}
static char *finish(char *b, size_t l)
{
    if (!b) { b = malloc(1); b[0] = 0; return b; }
    while (l && (b[l - 1] == '\n' || b[l - 1] == ' ')) b[--l] = 0;
    return b;
}
static int yes(const char *v) { return !strcmp(v, "yes") || !strcmp(v, "true") || !strcmp(v, "on") || !strcmp(v, "1"); }

int automations_parse(const char *src_in, Automation *list, int max)
{
    if (!src_in) return 0;
    size_t sl = strlen(src_in);
    char *src = malloc(sl + 1);
    memcpy(src, src_in, sl + 1);
    int n = 0, in_prompt = 0;
    Automation *a = NULL;
    char *b = NULL;
    size_t bl = 0, bc = 0;
    for (char *q = src; ; ) {
        char *nl = strchr(q, '\n');
        if (nl) *nl = 0;
        size_t L = strlen(q);
        if (L && q[L - 1] == '\r') q[--L] = 0;
        if (!strncmp(q, "## ", 3)) {
            if (a) { a->prompt = finish(b, bl); b = NULL; bl = bc = 0; }
            a = n < max ? &list[n++] : NULL;
            if (a) { memset(a, 0, sizeof *a); snprintf(a->name, sizeof a->name, "%s", q + 3); a->enabled = 1; }
            else { free(b); b = NULL; bl = bc = 0; }
            in_prompt = 0;
        } else if (a && !in_prompt && !strcmp(q, "---")) in_prompt = 1;
        else if (a && in_prompt) { if (bl) put(&b, &bl, &bc, "\n", 1); put(&b, &bl, &bc, q, L); }
        else if (a) {
            char *colon = strchr(q, ':');
            if (colon && colon - q < 12) {   /* "folder: C:\x" has a colon in the value too: the key is short */
                *colon = 0;
                char *val = colon + 1;
                while (*val == ' ') val++;
                if (!strcmp(q, "folder")) snprintf(a->folder, sizeof a->folder, "%s", val);
                else if (!strcmp(q, "agent")) snprintf(a->agent, sizeof a->agent, "%s", val);
                else if (!strcmp(q, "schedule")) snprintf(a->schedule, sizeof a->schedule, "%s", val);
                else if (!strcmp(q, "recipe")) snprintf(a->recipe, sizeof a->recipe, "%s", val);
                else if (!strcmp(q, "enabled")) a->enabled = yes(val);
            }
        }
        if (!nl) break;
        q = nl + 1;
    }
    if (a) a->prompt = finish(b, bl); else free(b);
    free(src);
    return n;
}

void automations_free(Automation *a, int n) { for (int i = 0; i < n; i++) { free(a[i].prompt); a[i].prompt = NULL; } }

static void local_tm(time_t t, struct tm *res)   /* the thread-safe localtime of each C library */
{
#ifdef _WIN32
    localtime_s(res, &t);
#else
    localtime_r(&t, res);
#endif
}

typedef struct { int kind; int hh, mm; long every; } Sched;   /* kind: 1 daily, 2 weekdays, 3 every */

static int parse(const char *spec, Sched *s)
{
    memset(s, 0, sizeof *s);
    if (!spec) return 0;
    while (*spec == ' ') spec++;
    char word[16] = "";
    int k = 0;
    while (*spec && *spec != ' ' && k < 15) word[k++] = (char)tolower((unsigned char)*spec++);
    word[k] = 0;
    while (*spec == ' ') spec++;
    if (!strcmp(word, "hourly")) { s->kind = 3; s->every = 3600; return 1; }
    if (!strcmp(word, "daily") || !strcmp(word, "weekdays")) {
        int hh, mm;
        if (sscanf(spec, "%d:%d", &hh, &mm) != 2 || hh < 0 || hh > 23 || mm < 0 || mm > 59) return 0;
        s->kind = word[0] == 'd' ? 1 : 2; s->hh = hh; s->mm = mm;
        return 1;
    }
    if (!strcmp(word, "every")) {
        long n; char unit = 0;
        if (sscanf(spec, "%ld%c", &n, &unit) != 2 || n <= 0) return 0;
        unit = (char)tolower((unsigned char)unit);
        if (unit == 'm') s->every = n * 60; else if (unit == 'h') s->every = n * 3600; else return 0;
        if (s->every < 300) return 0;   /* at least five minutes apart */
        s->kind = 3;
        return 1;
    }
    return 0;
}

int sched_valid(const char *spec) { Sched s; return parse(spec, &s); }

time_t sched_last_slot(const char *spec, time_t now)
{
    Sched s;
    if (!parse(spec, &s) || s.kind == 3) return 0;   /* "every": no fixed slots */
    for (int back = 0; back < 8; back++) {   /* today, then earlier days */
        time_t day = now - (time_t)back * 86400;
        struct tm tm;
        local_tm(day, &tm);
        tm.tm_hour = s.hh; tm.tm_min = s.mm; tm.tm_sec = 0; tm.tm_isdst = -1;
        time_t slot = mktime(&tm);
        struct tm chk;
        local_tm(slot, &chk);
        if (slot > now) continue;
        if (s.kind == 2 && (chk.tm_wday == 0 || chk.tm_wday == 6)) continue;   /* not at the weekend */
        return slot;
    }
    return 0;
}

int sched_due(const char *spec, time_t last_run, time_t now)
{
    Sched s;
    if (!last_run || !parse(spec, &s)) return 0;
    if (s.kind == 3) return now - last_run >= s.every;
    time_t slot = sched_last_slot(spec, now);
    return slot && slot > last_run && now - slot < 12 * 3600;   /* missed by more than 12 hours: skip it */
}

/* ---- what the desktop and c3code-server share (roadmap 114) ---- */

const char automations_quiet_marker[] = "NOTHING_TO_REPORT";

char *automations_message(const char *body, const char *name)
{
    if (!body) body = "";
    if (!name) name = "";
    size_t cap = strlen(body) + strlen(name) + 300;
    char *m = malloc(cap);
    if (!m) return NULL;
    snprintf(m, cap, "%s\n\n(This is the scheduled automation \"%s\". If there is nothing worth my attention, reply with exactly %s and nothing else.)",
             body, name, automations_quiet_marker);
    return m;
}

int automations_quiet(const char *reply)   /* the reply's last line is the marker (agents may narrate before it) */
{
    if (!reply) return 0;
    size_t L = strlen(reply);
    while (L && (reply[L - 1] == '\n' || reply[L - 1] == '\r' || reply[L - 1] == ' ' || reply[L - 1] == '`' || reply[L - 1] == '.')) L--;
    size_t st = L;
    while (st && reply[st - 1] != '\n') st--;
    while (st < L && (reply[st] == ' ' || reply[st] == '`')) st++;
    return L - st == sizeof automations_quiet_marker - 1 && !strncmp(reply + st, automations_quiet_marker, L - st);
}

time_t sched_next_run(const char *spec, time_t last_run, time_t now)
{
    Sched s;
    if (!parse(spec, &s)) return 0;
    if (s.kind == 3) { time_t n = (last_run ? last_run : now) + (time_t)s.every; return n > now ? n : now; }
    for (int ahead = 0; ahead < 9; ahead++) {   /* today, then the days after */
        time_t day = now + (time_t)ahead * 86400;
        struct tm tm;
        local_tm(day, &tm);
        tm.tm_hour = s.hh; tm.tm_min = s.mm; tm.tm_sec = 0; tm.tm_isdst = -1;
        time_t slot = mktime(&tm);
        struct tm chk;
        local_tm(slot, &chk);
        if (slot <= now) continue;
        if (s.kind == 2 && (chk.tm_wday == 0 || chk.tm_wday == 6)) continue;
        return slot;
    }
    return 0;
}

char *automations_set_enabled(const char *src, const char *name, int on)
{
    if (!src || !name) return NULL;
    size_t sl = strlen(src), nl = strlen(name);
    const char *sec = NULL;
    for (const char *q = src; q && *q; ) {   /* its "## name" line */
        if (!strncmp(q, "## ", 3) && !strncmp(q + 3, name, nl) && (q[3 + nl] == '\n' || q[3 + nl] == '\r' || !q[3 + nl])) { sec = q; break; }
        q = strchr(q, '\n');
        if (q) q++;
    }
    if (!sec) return NULL;
    const char *after = strchr(sec, '\n');
    after = after ? after + 1 : src + sl;
    const char *val = on ? "yes" : "no";
    char *o = malloc(sl + 32);
    if (!o) return NULL;
    for (const char *q = after; q && *q; ) {   /* its settings, until --- or the next section */
        const char *e = strchr(q, '\n');
        size_t L = e ? (size_t)(e - q) : strlen(q);
        if (L >= 3 && !strncmp(q, "---", 3)) break;
        if (!strncmp(q, "## ", 3)) break;
        if (!strncmp(q, "enabled:", 8)) {   /* there: its value changed */
            int k = snprintf(o, sl + 32, "%.*senabled: %s", (int)(q - src), src, val);
            snprintf(o + k, sl + 32 - (size_t)k, "%s", q + L - (L && q[L - 1] == '\r' ? 1 : 0));
            return o;
        }
        q = e ? e + 1 : NULL;
    }
    int k = snprintf(o, sl + 32, "%.*senabled: %s\n", (int)(after - src), src, val);   /* not there: after its name */
    snprintf(o + k, sl + 32 - (size_t)k, "%s", after);
    return o;
}
