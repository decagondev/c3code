/* c3code work: how related an earlier thread is (see memory_rank.h). */
#include <stdio.h>
#include <stdlib.h>
#include "work/memory_rank.h"
#include <ctype.h>
#include <string.h>

static const char *k_stop[] = { "the", "and", "for", "that", "this", "with", "you", "your", "are", "was", "but", "not", "can", "have",
    "has", "had", "its", "it's", "from", "they", "them", "then", "than", "there", "here", "what", "when", "where", "which", "who",
    "why", "how", "all", "any", "some", "into", "out", "our", "also", "just", "like", "please", "could", "would", "should", "will",
    "make", "made", "use", "using", "used", "get", "got", "let", "now", "again", "still", "about", "after", "before", "more", "one",
    "two", "file", "files", "code", "change", "changes", "work", "thing", "things", "need", "want", "fix", "add", NULL };

static int is_stop(const char *w) { for (int i = 0; k_stop[i]; i++) if (!strcmp(w, k_stop[i])) return 1; return 0; }

static int next_word(const char **p, char *w, int cap)   /* the next word, lower case; 0 at the end */
{
    const unsigned char *s = (const unsigned char *)*p;
    while (*s && !isalnum(*s) && *s != '_') s++;
    int n = 0;
    while (*s && (isalnum(*s) || *s == '_' || *s == '-' || *s == '\'')) { if (n < cap - 1) w[n++] = (char)tolower(*s); s++; }
    while (n && (w[n - 1] == '-' || w[n - 1] == '\'')) n--;
    w[n] = 0;
    *p = (const char *)s;
    return *s || n;
}

double mem_score(const char *query, const char *doc)
{
    if (!query || !doc) return 0;
    char qw[40][32];
    int nq = 0;
    char w[32];
    for (const char *p = query; nq < 40 && next_word(&p, w, sizeof w); ) {
        if (strlen(w) < 3 || is_stop(w)) continue;
        int dup = 0;
        for (int k = 0; k < nq; k++) if (!strcmp(qw[k], w)) dup = 1;
        if (!dup) strcpy(qw[nq++], w);
    }
    if (!nq) return 0;
    int hits[40] = { 0 };
    for (const char *p = doc; next_word(&p, w, sizeof w); ) {
        if (strlen(w) < 3) continue;
        for (int k = 0; k < nq; k++) {   /* "reconnect" also matches "reconnecting", "reconnects" */
            size_t L = strlen(qw[k]);
            if (!strncmp(w, qw[k], L) && strlen(w) <= L + 3) { if (hits[k] < 5) hits[k]++; break; }
        }
    }
    double score = 0;
    int matched = 0;
    for (int k = 0; k < nq; k++) if (hits[k]) { matched++; score += (1.0 + hits[k] * 0.25) * (strlen(qw[k]) >= 7 ? 1.5 : 1.0); }
    return matched >= 2 || (nq == 1 && matched) ? score / nq : 0;   /* one shared word alone is a coincidence */
}

int mem_top(const double *score, int n, int *out, int max)
{
    int k = 0;
    while (k < max) {   /* the best not taken yet, again and again */
        int best = -1;
        for (int i = 0; i < n; i++) {
            if (score[i] <= 0) continue;
            int taken = 0;
            for (int j = 0; j < k && !taken; j++) taken = out[j] == i;
            if (!taken && (best < 0 || score[i] > score[best])) best = i;
        }
        if (best < 0) break;
        out[k++] = best;
    }
    return k;
}

char *mem_digest(const char *title, const char *asks, const char *last)
{
    size_t cap = 4000;
    char *m = malloc(cap);
    snprintf(m, cap, "For context: an earlier thread in this project (\"%.150s\") worked on something related.\n\nWhat it was asked:\n%.900s\n"
                     "Its last answer:\n%.1800s\n\nUse what still applies; check the code, since it may have changed since.",
             title ? title : "", asks && *asks ? asks : "(nothing recorded)\n", last && *last ? last : "(none)");
    return m;
}

char *mem_list(const char *query, const char *const *titles, const int *order, int n)
{
    if (n <= 0) return NULL;
    size_t cap = 2400, L;
    char *m = malloc(cap);
    L = (size_t)snprintf(m, cap, "Earlier threads in this project about \"%.100s\":", query ? query : "");
    for (int i = 0; i < n && L < cap; i++) L += (size_t)snprintf(m + L, cap - L, "\n%d. %.120s", i + 1, titles[order[i]]);
    return m;
}
