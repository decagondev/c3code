/* c3code work: does the plain-language mode help? (see plain_trial.h) */
#include "work/plain_trial.h"
#include "work/plain_lang.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>


const char *plain_trial_measure_name(int m)
{
    static const char *const n[] = { "the definition of done", "turns", "cost", "risk flags in the change", "the checker's score", "the reply's length" };
    return m >= 0 && m < PT_MEASURES ? n[m] : "?";
}

int plain_trial_cmp(const PtSide *a, const PtSide *b, int m)   /* a: off; b: on */
{
    switch (m) {
    case PT_DONE: if (a->done < 0 || b->done < 0) return 0; return b->done > a->done ? 1 : b->done < a->done ? -1 : b->done_rounds < a->done_rounds ? 1 : b->done_rounds > a->done_rounds ? -1 : 0;
    case PT_TURNS: return b->turns < a->turns ? 1 : b->turns > a->turns ? -1 : 0;
    case PT_COST: {
        if (!a->has_cost || !b->has_cost) return 0;
        double hi = a->cost > b->cost ? a->cost : b->cost;
        double d = a->cost - b->cost; if (d < 0) d = -d;
        if (hi <= 0 || d < 0.1 * hi) return 0;   /* within 10%: about the same */
        return b->cost < a->cost ? 1 : -1;
    }
    case PT_RISKS: return b->risks < a->risks ? 1 : b->risks > a->risks ? -1 : 0;
    case PT_SCORE: if (!a->sentences || !b->sentences || abs(a->score - b->score) < 5) return 0; return b->score > a->score ? 1 : -1;
    case PT_WORDS: {
        int hi = a->words > b->words ? a->words : b->words;
        if (!hi || abs(a->words - b->words) * 10 < hi) return 0;   /* within 10% */
        return b->words < a->words ? 1 : -1;   /* (shorter, for the same task: better) */
    }
    }
    return 0;
}

static void cell(char *o, size_t cap, const PtSide *s, int m)
{
    switch (m) {
    case PT_DONE: snprintf(o, cap, "%s%s", s->done < 0 ? "no definition" : s->done ? "met" : "not met", s->done >= 0 && s->done_rounds ? (s->done_rounds == 1 ? " (1 hand-back)" : " (hand-backs)") : ""); break;
    case PT_TURNS: snprintf(o, cap, "%d", s->turns); break;
    case PT_COST: if (s->has_cost) snprintf(o, cap, "$%.4f", s->cost); else snprintf(o, cap, "-"); break;
    case PT_RISKS: snprintf(o, cap, "%d", s->risks); break;
    case PT_SCORE: if (s->sentences) snprintf(o, cap, "%d/100 (%d of %d marked)", s->score, s->marked, s->sentences); else snprintf(o, cap, "-"); break;
    case PT_WORDS: snprintf(o, cap, "%d words", s->words); break;
    }
}

char *plain_trial_report(const char *task, const PtSide *off, const PtSide *on)
{
    size_t cap = 4096 + (task ? strlen(task) : 0), n = 0;
    char *o = malloc(cap), a[80], b[80];
    n += (size_t)snprintf(o + n, cap - n, "**Does plain language help? One task, both ways.**\n\nThe task: %.600s\n\n| | without the mode | with it (%s) |\n|---|---|---|\n",
                          task ? task : "", plain_level_name(on->level));
    for (int m = 0; m < PT_MEASURES; m++) {
        cell(a, sizeof a, off, m);
        cell(b, sizeof b, on, m);
        n += (size_t)snprintf(o + n, cap - n, "| %s | %s | %s |\n", plain_trial_measure_name(m), a, b);
    }
    n += (size_t)snprintf(o + n, cap - n, "| the change | %d files, +%d -%d | %d files, +%d -%d |\n\n", off->files, off->add, off->del, on->files, on->add, on->del);
    int better[PT_MEASURES], nb = 0, nw = 0, ns = 0;
    for (int m = 0; m < PT_MEASURES; m++) { better[m] = plain_trial_cmp(off, on, m); nb += better[m] > 0; nw += better[m] < 0; ns += !better[m]; }
    const char *lead = nb && !nw ? "With the mode, it did better" : nw && !nb ? "With the mode, it did worse" : nb || nw ? "Mixed" : "No clear difference";
    n += (size_t)snprintf(o + n, cap - n, "**%s on this task.**", lead);
    for (int k = 1; k >= -1; k -= 2) {
        int first = 1;
        for (int m = 0; m < PT_MEASURES; m++) if (better[m] == k) {
            n += (size_t)snprintf(o + n, cap - n, "%s%s", first ? (k > 0 ? " Better with it: " : " Worse with it: ") : ", ", plain_trial_measure_name(m));
            first = 0;
        }
        if (!first) n += (size_t)snprintf(o + n, cap - n, ".");
    }
    if (ns) {
        int first = 1;
        for (int m = 0; m < PT_MEASURES; m++) if (!better[m]) { n += (size_t)snprintf(o + n, cap - n, "%s%s", first ? " About the same: " : ", ", plain_trial_measure_name(m)); first = 0; }
        n += (size_t)snprintf(o + n, cap - n, ".");
    }
    snprintf(o + n, cap - n, "\n\nHow far to trust it: one run of each, and agents vary from run to run, so a difference here can be chance. Try a few "
             "tasks before you decide. The checker's marks and the risk rules are heuristics; the definition of done, the turns and the cost are counted.");
    return o;
}

static cJSON *side_json(const PtSide *s)
{
    cJSON *o = cJSON_CreateObject();
    cJSON_AddStringToObject(o, "level", plain_level_name(s->level));
    cJSON_AddNumberToObject(o, "turns", s->turns);
    if (s->has_cost) cJSON_AddNumberToObject(o, "cost", s->cost);
    cJSON_AddNumberToObject(o, "done", s->done);
    cJSON_AddNumberToObject(o, "done_rounds", s->done_rounds);
    cJSON_AddNumberToObject(o, "files", s->files);
    cJSON_AddNumberToObject(o, "add", s->add);
    cJSON_AddNumberToObject(o, "del", s->del);
    cJSON_AddNumberToObject(o, "risks", s->risks);
    cJSON_AddNumberToObject(o, "score", s->score);
    cJSON_AddNumberToObject(o, "sentences", s->sentences);
    cJSON_AddNumberToObject(o, "marked", s->marked);
    cJSON_AddNumberToObject(o, "words", s->words);
    return o;
}

cJSON *plain_trial_json(const char *task, const PtSide *off, const PtSide *on)
{
    cJSON *o = cJSON_CreateObject(), *c = cJSON_CreateObject();
    cJSON_AddStringToObject(o, "task", task ? task : "");
    cJSON_AddItemToObject(o, "off", side_json(off));
    cJSON_AddItemToObject(o, "on", side_json(on));
    for (int m = 0; m < PT_MEASURES; m++) cJSON_AddNumberToObject(c, plain_trial_measure_name(m), plain_trial_cmp(off, on, m));
    cJSON_AddItemToObject(o, "compared", c);   /* 1: better with the mode, -1: worse, 0: about the same */
    char *md = plain_trial_report(task, off, on);
    cJSON_AddStringToObject(o, "report", md);
    free(md);
    return o;
}
