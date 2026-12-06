/* c3code work: the prompt sharpener's request (roadmap 112). See sharpen_brief.h. Portable C. */
#include "work/sharpen_brief.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

char *sharpen_brief_prompt(const char *text)
{
    if (!text) text = "";
    size_t cap = strlen(text) + 1200;
    char *pr = malloc(cap);
    if (!pr) return NULL;
    snprintf(pr, cap, "Rewrite this request as a clear brief for a coding agent working in this repository. Keep the person's intent exactly; don't "
             "invent requirements. You may look at the code to name the right files. Use this shape:\n\n"
             "<one line: the goal>\n\nAcceptance criteria:\n- <verifiable outcome>\n\nLikely files: @path ... (only files you checked exist)\n\n"
             "Open questions: (at most three, only if the request is genuinely ambiguous; leave the section out otherwise)\n\n"
             "Reply with the brief only, nothing before or after it.\n\nThe request:\n%s", text);
    return pr;
}

char *sharpen_brief_clean(char *reply)
{
    if (!reply) return reply;
    size_t L = strlen(reply);
    while (L && (reply[L - 1] == '\n' || reply[L - 1] == '\r' || reply[L - 1] == ' ' || reply[L - 1] == '\t')) reply[--L] = 0;
    char *s = reply;
    while (*s == '\n' || *s == '\r' || *s == ' ') s++;
    if (!strncmp(s, "```", 3) && L >= 6 && !strcmp(reply + L - 3, "```")) {   /* the whole of it fenced */
        char *nl = strchr(s, '\n');
        char *end = reply + L - 3;
        if (nl && nl < end) {
            *end = 0;
            s = nl + 1;
            size_t n = strlen(s);
            while (n && (s[n - 1] == '\n' || s[n - 1] == '\r' || s[n - 1] == ' ')) s[--n] = 0;
        }
    }
    if (s != reply) memmove(reply, s, strlen(s) + 1);
    return reply;
}
