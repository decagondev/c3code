/* c3code work: project notes (roadmap 118). See project_notes.h. Portable C. */
#include "work/project_notes.h"
#include "cJSON.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

char *notes_prompt(const char *agents_md, const char *asked, const char *reply)
{
    size_t cap = 9000 + 4000;
    char *pr = malloc(cap);
    if (!pr) return NULL;
    snprintf(pr, cap,
        "You keep this repository's AGENTS.md: short, durable rules for coding agents working here (conventions, commands to run, gotchas, "
        "where things live). From the exchange below, propose at most three NEW rules that would clearly help future work here. Only rules "
        "the exchange supports, nothing already in AGENTS.md, nothing about this one task. Don't change any files.\n\n"
        "Reply with one JSON object per line, like {\"rule\": \"Run npm run lint before committing.\"}, or reply NONE.\n\n"
        "AGENTS.md now:\n%.3000s\n\nThe request:\n%.1500s\n\nThe agent's reply:\n%.5000s\n",
        agents_md && *agents_md ? agents_md : "(none yet)", asked ? asked : "", reply ? reply : "");
    return pr;
}

int notes_parse(const char *answer, char rules[][NOTES_RULE], int max)
{
    if (!answer) return 0;
    size_t L = strlen(answer);
    char *a = malloc(L + 1);
    if (!a) return 0;
    memcpy(a, answer, L + 1);
    int count = 0;
    for (char *line = a, *next; line && count < max; line = next) {   /* (line by line, by hand: strtok_r isn't everywhere) */
        next = strchr(line, '\n');
        if (next) *next++ = 0;
        char *p = line;
        while (*p == ' ' || *p == '`') p++;
        if (*p != '{') continue;
        cJSON *j = cJSON_Parse(p);
        const char *r = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(j, "rule"));
        if (r && *r && !strchr(r, '\n') && strlen(r) < NOTES_RULE) snprintf(rules[count++], NOTES_RULE, "%s", r);
        cJSON_Delete(j);
    }
    free(a);
    return count;
}

char *notes_add(const char *cur, const char *rule)
{
    size_t cap = (cur ? strlen(cur) : 0) + strlen(rule ? rule : "") + 64;
    char *out = malloc(cap);
    if (!out) return NULL;
    if (!rule) rule = "";
    if (!cur || !*cur) snprintf(out, cap, "# Notes for coding agents\n\n## Notes\n\n- %s\n", rule);
    else if (strstr(cur, "\n## Notes")) snprintf(out, cap, "%s%s- %s\n", cur, cur[strlen(cur) - 1] == '\n' ? "" : "\n", rule);
    else snprintf(out, cap, "%s%s\n## Notes\n\n- %s\n", cur, cur[strlen(cur) - 1] == '\n' ? "" : "\n", rule);
    return out;
}

int notes_claude_main(int agents_there, int claude_there) { return !agents_there && claude_there; }

int notes_lines(const char *s) { int n = s && *s ? 1 : 0; for (; s && *s; s++) if (*s == '\n' && s[1]) n++; return n; }   /* (roadmap 132) */

void notes_length_words(int n, char *out, size_t cap)
{
    snprintf(out, cap, n <= 60 ? "%d lines \xE2\x80\x94 short and focused: good." : n <= 300 ? "%d lines \xE2\x80\x94 fine; shorter usually works better (agents follow fewer instructions more reliably)."
             : "%d lines \xE2\x80\x94 long: agents follow long instruction files less reliably. Move detail into separate docs and point to them.", n);
}

char *notes_claude_import(const char *cl)
{
    if (cl && strstr(cl, "@AGENTS.md")) return NULL;
    size_t cap = (cl ? strlen(cl) : 0) + 64;
    char *o = malloc(cap);
    if (o) snprintf(o, cap, "@AGENTS.md\n%s%s", cl && *cl ? "\n" : "", cl ? cl : "");
    return o;
}

const char *notes_draft_prompt(void)
{
    return "Write (or improve) AGENTS.md at the root of this repository: the onboarding notes every coding agent reads before working here. "
           "Study the project first. Include only what an agent can't easily infer: the exact commands to build, test, lint and run; "
           "how the code is organised; conventions that differ from the defaults; gotchas and things never to do. Keep it under 60 lines; "
           "point to existing docs instead of copying them. Don't change any other file.";
}
