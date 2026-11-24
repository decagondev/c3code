/* c3code work: the plain-language checker (roadmap 26), portable, deterministic, no model. It reads prose (an agent's
 * reply, a commit message), leaves code out (fenced blocks, `spans`, indented lines, URLs, paths), splits it into
 * paragraphs and sentences, and marks what breaks a rule: a sentence too long for its kind (an instruction 20 words, a
 * description 25), more than one instruction in a sentence, the passive, more than 3 nouns together, a paragraph of more
 * than 6 sentences, vague words (c3code's own list, not the STE dictionary), contractions (strict), and, with a copy of
 * the ASD-STE100 dictionary you provide, words outside it. Heuristics, said as such: it marks what to look at again,
 * and scores how much keeps to the rules. The worst sentences can go back to the agent to rewrite. */
#ifndef C3_STE_CHECK_H
#define C3_STE_CHECK_H
#include <stddef.h>
#include "cJSON.h"

enum { STE_LENGTH, STE_MULTI, STE_PASSIVE, STE_NOUNS, STE_PARAGRAPH, STE_VAGUE, STE_CONTRACTION, STE_DICT, STE_RULES };
typedef struct { int rule, sentence; size_t start, len; char what[160]; } SteMark;   /* start, len: in the text checked */
typedef struct { size_t start, len; int words, paragraph, instruction, nmarks; } SteSentence;
typedef struct {
    SteSentence *s; int ns;
    SteMark *m; int nm;
    int paragraphs, count[STE_RULES];
    int score;                 /* sentences with no mark, of 100 (100: nothing to check) */
    int level;                 /* the rules it checked (work/plain_lang's level; off: standard's) */
} SteReport;

typedef struct { char **w; int n, cap; } SteDict;   /* words, lowercase, sorted */
int ste_dict_load(SteDict *d, const char *path, char *err, size_t cap);   /* a word a line (or a CSV's first column); # comments */
int ste_dict_parse(SteDict *d, const char *text);
int ste_dict_has(const SteDict *d, const char *word);   /* (its form: -s, -es, -ed, -ing tried off too) */
void ste_dict_free(SteDict *d);

const char *ste_rule_name(int rule);   /* "too long", "more than one instruction", "passive", ... */
int ste_rule_in(int rule, int level);  /* does this level check it */
/* check text at a level (PL_LIGHT..PL_STRICT; PL_OFF: as standard); dict NULL: no dictionary */
void ste_check(const char *text, int level, const SteDict *dict, SteReport *out);
void ste_report_free(SteReport *r);
/* the report as markdown (a new string): the score, the counts, each sentence with a mark, its marks named, the words
 * marked in bold; at most max sentences (0: all) */
char *ste_report_md(const char *text, const SteReport *r, int max);
cJSON *ste_report_json(const char *text, const SteReport *r);
/* the worst n sentences (most marks, the longest first), as indexes (how many) */
int ste_worst(const SteReport *r, int *idx, int n);
/* the message that hands them back to the agent (a new string), or NULL if nothing's worth it */
char *ste_handback(const char *text, const SteReport *r, int n);

#endif
