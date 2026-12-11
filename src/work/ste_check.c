/* c3code work: the plain-language checker (see ste_check.h). Word lists here are c3code's own. */
#include "work/ste_check.h"
#include "work/plain_lang.h"
#include "platform/platform.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

/* ---- word lists ---- */

static const char *const k_imperative[] = {
    "add", "allow", "apply", "ask", "avoid", "build", "call", "change", "check", "choose", "clean", "clear", "click", "clone", "close",
    "commit", "compare", "configure", "confirm", "connect", "copy", "create", "define", "delete", "deploy", "disable", "do", "don't",
    "download", "drop", "edit", "enable", "ensure", "enter", "export", "find", "fix", "follow", "get", "give", "go", "import", "include",
    "install", "keep", "let", "list", "load", "look", "make", "mark", "merge", "move", "name", "never", "note", "open", "pass", "paste",
    "pick", "pull", "push", "put", "read", "rebase", "rebuild", "record", "reload", "remove", "rename", "replace", "reset", "restart",
    "restore", "retry", "revert", "review", "rewrite", "run", "save", "see", "select", "send", "set", "show", "skip", "sort", "split",
    "start", "stop", "tell", "test", "try", "turn", "type", "uninstall", "update", "upgrade", "upload", "use", "verify", "wait", "write", NULL
};
static const char *const k_be[] = { "is", "are", "was", "were", "be", "been", "being", "am", "isn't", "aren't", "wasn't", "weren't", NULL };
static const char *const k_irregular[] = {
    "begun", "bound", "bought", "brought", "built", "caught", "chosen", "done", "drawn", "driven", "fed", "found", "given", "gone", "grown",
    "held", "hidden", "kept", "known", "laid", "led", "left", "lent", "lost", "made", "meant", "met", "paid", "put", "read", "run", "said",
    "seen", "sent", "set", "shown", "shut", "sold", "spent", "split", "spoken", "stolen", "struck", "taken", "taught", "thrown", "told",
    "understood", "won", "written", "broken", "forgotten", "frozen", "rewritten", "overwritten", "undone", NULL
};
static const char *const k_function[] = {   /* words that end a run of nouns */
    "a", "an", "the", "this", "that", "these", "those", "and", "or", "but", "nor", "if", "then", "else", "when", "while", "because", "so",
    "of", "in", "on", "at", "to", "for", "from", "by", "with", "without", "into", "onto", "over", "under", "after", "before", "about",
    "between", "through", "during", "per", "as", "than", "not", "no", "yes", "it", "its", "it's", "they", "them", "their", "we", "our", "you",
    "your", "i", "my", "he", "she", "his", "her", "who", "which", "what", "where", "how", "why", "all", "any", "each", "every", "both", "either",
    "neither", "more", "most", "less", "least", "one", "two", "three", "can", "could", "will", "would", "shall", "should", "may", "might",
    "must", "do", "does", "did", "has", "have", "had", "there", "here", "also", "only", "now", "again", "out", "up", "down", "off", "new",
    "old", "same", "other", "own", "such", "very", "just", "too", NULL
};
static const char *const k_vague[] = {
    "appropriate", "appropriately", "various", "several", "some", "somehow", "something", "stuff", "things", "thing", "etc", "basically",
    "simply", "quite", "rather", "fairly", "really", "probably", "maybe", "perhaps", "relevant", "proper", "properly", "suitable",
    "significant", "significantly", "numerous", "certain", "somewhat", "arguably", "generally", "usually", "often", "sometimes", NULL
};
static const char *const k_vague_phrase[] = { "and so on", "as needed", "if necessary", "kind of", "sort of", "and/or", "as appropriate", NULL };

static int in_list(const char *const *l, const char *w) { for (; *l; l++) if (!strcmp(*l, w)) return 1; return 0; }

/* ---- the dictionary you provide ---- */

static int cmp_str(const void *a, const void *b) { return strcmp(*(char *const *)a, *(char *const *)b); }
int ste_dict_parse(SteDict *d, const char *text)
{
    memset(d, 0, sizeof *d);
    for (const char *p = text; p && *p; ) {
        const char *e = strchr(p, '\n');
        size_t n = e ? (size_t)(e - p) : strlen(p);
        char w[80];
        size_t k = 0;
        for (size_t i = 0; i < n && k + 1 < sizeof w; i++) {
            char c = p[i];
            if (c == ',' || c == '\t' || c == ';' || c == '(') break;   /* a CSV's first column; "WORD (n)" */
            if (c == '#') { k = 0; break; }
            if (c == '"' || c == '\r') continue;
            w[k++] = (char)tolower((unsigned char)c);
        }
        while (k && w[k - 1] == ' ') k--;
        size_t s0 = 0;
        while (s0 < k && w[s0] == ' ') s0++;
        w[k] = 0;
        if (k > s0) {
            if (d->n == d->cap) { d->cap = d->cap ? d->cap * 2 : 1024; d->w = realloc(d->w, sizeof *d->w * (size_t)d->cap); }
            d->w[d->n] = malloc(k - s0 + 1);
            memcpy(d->w[d->n], w + s0, k - s0 + 1);
            d->n++;
        }
        p = e ? e + 1 : NULL;
    }
    if (d->n > 1) qsort(d->w, (size_t)d->n, sizeof *d->w, cmp_str);
    return d->n;
}
int ste_dict_load(SteDict *d, const char *path, char *err, size_t cap)
{
    char *s = pl_read_file(path, NULL);
    if (!s) { memset(d, 0, sizeof *d); snprintf(err, cap, "couldn't read %s", path); return 0; }
    int n = ste_dict_parse(d, s);
    free(s);
    if (!n) { snprintf(err, cap, "%s has no words (one a line)", path); return 0; }
    return n;
}
static int dict_exact(const SteDict *d, const char *w)
{
    char *key = (char *)w;
    return d && d->n && bsearch(&key, d->w, (size_t)d->n, sizeof *d->w, cmp_str) != NULL;
}
int ste_dict_has(const SteDict *d, const char *w)
{
    if (dict_exact(d, w)) return 1;
    size_t n = strlen(w);
    char b[80];
    static const char *const suf[] = { "s", "es", "ed", "d", "ing", NULL };
    for (int i = 0; suf[i]; i++) {
        size_t L = strlen(suf[i]);
        if (n > L + 2 && n < sizeof b && !strcmp(w + n - L, suf[i])) { memcpy(b, w, n - L); b[n - L] = 0; if (dict_exact(d, b)) return 1; }
    }
    if (n > 4 && n < sizeof b && !strcmp(w + n - 3, "ies")) { memcpy(b, w, n - 3); strcpy(b + n - 3, "y"); if (dict_exact(d, b)) return 1; }
    return 0;
}
void ste_dict_free(SteDict *d) { for (int i = 0; i < d->n; i++) free(d->w[i]); free(d->w); memset(d, 0, sizeof *d); }

const char *ste_rule_name(int r)
{
    static const char *const n[] = { "too long", "more than one instruction", "passive", "more than 3 nouns together", "a long paragraph", "a vague word",
                                     "a contraction", "not in the dictionary" };
    return r >= 0 && r < STE_RULES ? n[r] : "?";
}
int ste_rule_in(int r, int level)
{
    if (level <= PL_OFF) level = PL_STANDARD;
    if (r == STE_LENGTH || r == STE_MULTI || r == STE_PASSIVE) return 1;
    if (r == STE_NOUNS || r == STE_PARAGRAPH || r == STE_VAGUE) return level >= PL_STANDARD;
    if (r == STE_CONTRACTION) return level >= PL_STRICT;
    return r == STE_DICT;   /* (only with a dictionary) */
}

/* ---- reading the prose ---- */

typedef struct { size_t s, e; int code, url; char low[64]; } Tok;
static int wordch(const unsigned char *p) { return isalnum(*p) || *p == '\'' || *p == '-' || *p == '_' || (p[0] == 0xE2 && p[1] == 0x80 && p[2] == 0x99) || *p >= 0xC0 || (*p >= 0x80 && *p < 0xC0); }

static void add_mark(SteReport *r, int rule, int sentence, size_t start, size_t len, const char *what)
{
    if (r->nm % 32 == 0) r->m = realloc(r->m, sizeof *r->m * (size_t)(r->nm + 32));
    SteMark *m = &r->m[r->nm++];
    m->rule = rule; m->sentence = sentence; m->start = start; m->len = len;
    snprintf(m->what, sizeof m->what, "%s", what);
    r->count[rule]++;
    r->s[sentence].nmarks++;
}

static void check_sentence(const char *text, SteReport *r, int si, const Tok *t, int nt, int level, const SteDict *dict)
{
    SteSentence *s = &r->s[si];
    char w[200];
    int words = 0;
    for (int i = 0; i < nt; i++) if (!t[i].url) words++;
    s->words = words;
    int first = 0;
    while (first < nt && t[first].code) first++;
    s->instruction = first < nt && in_list(k_imperative, t[first].low) && text[s->start + s->len - 1] != '?';
    if (first + 1 < nt && !strcmp(t[first].low, "do") && !strcmp(t[first + 1].low, "not")) s->instruction = 1;
    int limit = s->instruction ? 20 : 25;
    if (words > limit) {
        snprintf(w, sizeof w, "%d words (%s: at most %d)", words, s->instruction ? "an instruction" : "a description", limit);
        add_mark(r, STE_LENGTH, si, s->start, s->len, w);
    }
    for (int i = 1; s->instruction && i < nt; i++) {   /* "... and push the branch", "...; then run it" */
        if (t[i].code || !in_list(k_imperative, t[i].low) || !strcmp(t[i].low, "do")) continue;
        int joined = !strcmp(t[i - 1].low, "and") || !strcmp(t[i - 1].low, "then");
        for (size_t k = t[i - 1].e; k < t[i].s && !joined; k++) if (text[k] == ';') joined = 1;
        if (joined) {
            snprintf(w, sizeof w, "\"%s\": another instruction (one a sentence)", t[i].low);
            add_mark(r, STE_MULTI, si, t[i].s, t[i].e - t[i].s, w);
            break;
        }
    }
    for (int i = 0; i + 1 < nt; i++) {   /* be + (adverb or "not") + a participle */
        if (t[i].code || !in_list(k_be, t[i].low)) continue;
        int j = i + 1;
        if (j < nt && (!strcmp(t[j].low, "not") || (strlen(t[j].low) > 3 && !strcmp(t[j].low + strlen(t[j].low) - 2, "ly")))) j++;
        if (j >= nt || t[j].code) continue;
        const char *p = t[j].low;
        size_t L = strlen(p);
        int part = (L > 3 && !strcmp(p + L - 2, "ed") && strcmp(p + L - 3, "eed")) || in_list(k_irregular, p);
        if (!part) continue;
        snprintf(w, sizeof w, "\"%.*s\": say who or what does it", (int)(t[j].e - t[i].s) < 80 ? (int)(t[j].e - t[i].s) : 80, text + t[i].s);
        add_mark(r, STE_PASSIVE, si, t[i].s, t[j].e - t[i].s, w);
    }
    if (ste_rule_in(STE_NOUNS, level)) {   /* more than 3 nouns (or words describing them) together, with nothing between them */
        int run = 0, at = 0;
        for (int i = 0; i <= nt; i++) {
            int noun = 0, apart = 0;
            if (i < nt && !t[i].code && !t[i].url && !(i == first && s->instruction)) {
                const char *p = t[i].low;
                size_t L = strlen(p);
                noun = L > 1 && isalpha((unsigned char)p[0]) && !in_list(k_function, p) && !in_list(k_be, p) && !in_list(k_imperative, p) && !in_list(k_vague, p)
                       && !(L > 3 && (!strcmp(p + L - 2, "ly") || !strcmp(p + L - 3, "ing") || !strcmp(p + L - 2, "ed")));
            }
            if (noun && run) for (size_t k = t[i - 1].e; k < t[i].s; k++) if (text[k] != ' ' && text[k] != '-') { apart = 1; break; }
            if (noun && !apart) { if (!run) at = i; run++; continue; }
            if (run > 3) {
                snprintf(w, sizeof w, "%d nouns together: \"%.*s\"", run, (int)(t[at + run - 1].e - t[at].s) < 100 ? (int)(t[at + run - 1].e - t[at].s) : 100, text + t[at].s);
                add_mark(r, STE_NOUNS, si, t[at].s, t[at + run - 1].e - t[at].s, w);
            }
            run = noun ? 1 : 0;   /* (apart: a new run starts here) */
            at = i;
        }
    }
    if (ste_rule_in(STE_VAGUE, level)) {
        for (int i = 0; i < nt; i++) if (!t[i].code && in_list(k_vague, t[i].low)) {
            snprintf(w, sizeof w, "\"%s\": say exactly what", t[i].low);
            add_mark(r, STE_VAGUE, si, t[i].s, t[i].e - t[i].s, w);
        }
        char low[2400];
        size_t n = s->len < sizeof low - 1 ? s->len : sizeof low - 1;
        for (size_t k = 0; k < n; k++) low[k] = (char)tolower((unsigned char)text[s->start + k]);
        low[n] = 0;
        for (int i = 0; k_vague_phrase[i]; i++) {
            const char *f = strstr(low, k_vague_phrase[i]);
            if (f) { snprintf(w, sizeof w, "\"%s\": say exactly what", k_vague_phrase[i]); add_mark(r, STE_VAGUE, si, s->start + (size_t)(f - low), strlen(k_vague_phrase[i]), w); }
        }
    }
    if (ste_rule_in(STE_CONTRACTION, level)) {
        for (int i = 0; i < nt; i++) {
            if (t[i].code) continue;
            const char *p = t[i].low;
            static const char *const ks[] = { "it's", "that's", "there's", "what's", "here's", "let's", "who's", "where's", NULL };
            if (in_list(ks, p) || strstr(p, "n't") || strstr(p, "'re") || strstr(p, "'ve") || strstr(p, "'ll") || strstr(p, "'m") || (strlen(p) > 2 && !strcmp(p + strlen(p) - 2, "'d"))) {
                snprintf(w, sizeof w, "\"%s\": write it out", p);
                add_mark(r, STE_CONTRACTION, si, t[i].s, t[i].e - t[i].s, w);
            }
        }
    }
    if (dict && dict->n) {
        for (int i = 0; i < nt; i++) {
            if (t[i].code || t[i].url) continue;
            const unsigned char *o = (const unsigned char *)text + t[i].s;
            const char *p = t[i].low;
            int alpha = 1;
            for (const char *c = p; *c; c++) if (!isalpha((unsigned char)*c) && *c != '-' && *c != '\'') alpha = 0;
            if (!alpha || (isupper(*o) && i != first) || strlen(p) < 2) continue;   /* names, numbers, technical words in capitals: STE allows them */
            if (!ste_dict_has(dict, p)) { snprintf(w, sizeof w, "\"%s\" isn't in the dictionary", p); add_mark(r, STE_DICT, si, t[i].s, t[i].e - t[i].s, w); }
        }
    }
}

static int abbrev_before(const char *text, size_t dot)   /* "e.g.", "i.e.", "etc.", "vs.", "Dr." */
{
    static const char *const ab[] = { "e.g", "i.e", "etc", "vs", "cf", "approx", "dr", "mr", "ms", "no", "fig", NULL };
    size_t b = dot;
    while (b > 0 && (isalpha((unsigned char)text[b - 1]) || text[b - 1] == '.')) b--;
    char w[12];
    size_t n = dot - b;
    if (!n || n >= sizeof w) return 0;
    for (size_t i = 0; i < n; i++) w[i] = (char)tolower((unsigned char)text[b + i]);
    w[n] = 0;
    return in_list(ab, w);
}

static void close_sentence(const char *text, SteReport *r, int *cap_s, size_t start, size_t end, int para, int *para_sents, const Tok *t, int nt, const SteDict *dict)
{
    if (r->ns == *cap_s) { *cap_s *= 2; r->s = realloc(r->s, sizeof *r->s * (size_t)*cap_s); }
    r->s[r->ns] = (SteSentence){ start, end - start, 0, para, 0, 0 };
    check_sentence(text, r, r->ns, t, nt, r->level, dict);
    if (++*para_sents == 7 && ste_rule_in(STE_PARAGRAPH, r->level)) add_mark(r, STE_PARAGRAPH, r->ns, start, end - start, "the paragraph's 7th sentence: at most 6 to a paragraph, on one topic");
    r->ns++;
}

void ste_check(const char *text, int level, const SteDict *dict, SteReport *r)
{
    memset(r, 0, sizeof *r);
    r->level = level > PL_OFF ? level : PL_STANDARD;
    if (!text) { r->score = 100; return; }
    size_t L = strlen(text);
    int cap_s = 16;
    r->s = malloc(sizeof *r->s * (size_t)cap_s);
    Tok *t = malloc(sizeof *t * 512);
    int nt = 0, fence = 0, para = 0, para_open = 0, para_sents = 0;
    size_t sent_start = (size_t)-1;
    for (size_t ls = 0; ls < L; ) {   /* a line at a time */
        size_t le = ls;
        while (le < L && text[le] != '\n') le++;
        size_t i = ls;
        while (i < le && (text[i] == ' ' || text[i] == '\t')) i++;
        int indent = (int)(i - ls), blank = i == le, skip = 0, item = 0;
        if (le - i >= 3 && (!strncmp(text + i, "```", 3) || !strncmp(text + i, "~~~", 3))) { fence = !fence; skip = 1; }
        else if (fence || (indent >= 4 && !para_open) || text[i] == '|' || text[i] == '#' || text[i] == '>') skip = 1;
        if (!skip && !blank) {   /* a list item: a paragraph of its own */
            size_t k = i;
            if ((text[k] == '-' || text[k] == '*' || text[k] == '+') && k + 1 < le && text[k + 1] == ' ') { item = 1; i = k + 2; }
            else { while (k < le && isdigit((unsigned char)text[k])) k++; if (k > i && k + 1 < le && (text[k] == '.' || text[k] == ')') && text[k + 1] == ' ') { item = 1; i = k + 2; } }
        }
        int ends_para = blank || skip || item;
        if (ends_para && sent_start != (size_t)-1 && nt) {   /* what's left of a sentence the paragraph ends (a list item, a line before a blank) */
            close_sentence(text, r, &cap_s, sent_start, t[nt - 1].e, para, &para_sents, t, nt, dict);
            nt = 0;
            sent_start = (size_t)-1;
        }
        if (ends_para) { para_open = 0; para_sents = 0; }
        if (skip || blank) { ls = le + 1; continue; }
        if (!para_open) { para_open = 1; para++; }
        for (size_t k = i; k < le; ) {
            unsigned char c = (unsigned char)text[k];
            if (c == '`') {   /* a code span: a word, not read */
                size_t e = k + 1;
                while (e < le && text[e] != '`') e++;
                if (sent_start == (size_t)-1) sent_start = k;
                if (nt < 512) t[nt++] = (Tok){ k, e < le ? e + 1 : le, 1, 0, "" };
                k = e < le ? e + 1 : le;
                continue;
            }
            if (!strncmp(text + k, "http://", 7) || !strncmp(text + k, "https://", 8)) {
                size_t e = k;
                while (e < le && text[e] != ' ' && text[e] != ')') e++;
                if (sent_start == (size_t)-1) sent_start = k;
                if (nt < 512) t[nt++] = (Tok){ k, e, 1, 1, "" };
                k = e;
                continue;
            }
            if (wordch((const unsigned char *)text + k)) {
                size_t e = k;
                while (e < le && (wordch((const unsigned char *)text + e) || (text[e] == '.' && e + 1 < le && wordch((const unsigned char *)text + e + 1)) || text[e] == '/')) e++;
                while (e > k && (text[e - 1] == '-' || text[e - 1] == '\'')) e--;
                if (e == k) { k++; continue; }   /* a hyphen or an apostrophe standing alone ("a - b", "after: -"): not a word; past it (it looped here for ever) */
                if (sent_start == (size_t)-1) sent_start = k;
                if (nt < 512) {
                    Tok x = { k, e, 0, 0, "" };
                    size_t n = 0;
                    int pathy = 0;
                    for (size_t q = k; q < e && n + 1 < sizeof x.low; q++) {
                        unsigned char ch = (unsigned char)text[q];
                        if (ch == '.' || ch == '/' || ch == '_') pathy = 1;
                        if (ch == 0xE2 && q + 2 < e && (unsigned char)text[q + 1] == 0x80 && (unsigned char)text[q + 2] == 0x99) { x.low[n++] = '\''; q += 2; continue; }
                        x.low[n++] = (char)tolower(ch);
                    }
                    x.low[n] = 0;
                    x.code = pathy;   /* app.js, src/x, some_name: a name, not a word */
                    t[nt++] = x;
                }
                k = e;
                continue;
            }
            if ((c == '.' || c == '!' || c == '?') && sent_start != (size_t)-1 && (k + 1 >= le || text[k + 1] == ' ' || text[k + 1] == '"' || text[k + 1] == ')') && !(c == '.' && abbrev_before(text, k))) {
                close_sentence(text, r, &cap_s, sent_start, k + 1, para, &para_sents, t, nt, dict);
                nt = 0;
                sent_start = (size_t)-1;
            }
            k++;
        }
        ls = le + 1;
    }
    if (sent_start != (size_t)-1 && nt) close_sentence(text, r, &cap_s, sent_start, t[nt - 1].e, para, &para_sents, t, nt, dict);
    free(t);
    r->paragraphs = para;
    int clean = 0;
    for (int i = 0; i < r->ns; i++) clean += !r->s[i].nmarks;
    r->score = r->ns ? clean * 100 / r->ns : 100;
}

void ste_report_free(SteReport *r) { free(r->s); free(r->m); memset(r, 0, sizeof *r); }

int ste_worst(const SteReport *r, int *idx, int n)
{
    int k = 0;
    char *used = calloc((size_t)(r->ns ? r->ns : 1), 1);
    while (k < n) {
        int best = -1;
        for (int i = 0; i < r->ns; i++) {
            if (used[i] || !r->s[i].nmarks) continue;
            if (best < 0 || r->s[i].nmarks > r->s[best].nmarks || (r->s[i].nmarks == r->s[best].nmarks && r->s[i].words > r->s[best].words)) best = i;
        }
        if (best < 0) break;
        used[best] = 1;
        idx[k++] = best;
    }
    free(used);
    if (k > 1) for (int a = 0; a < k; a++) for (int b = a + 1; b < k; b++) if (idx[b] < idx[a]) { int x = idx[a]; idx[a] = idx[b]; idx[b] = x; }   /* (in their order) */
    return k;
}

static void cat(char **o, size_t *n, size_t *cap, const char *s, size_t len)
{
    if (*n + len + 1 > *cap) { while (*n + len + 1 > *cap) *cap *= 2; *o = realloc(*o, *cap); }
    memcpy(*o + *n, s, len);
    *n += len;
    (*o)[*n] = 0;
}
static void catf(char **o, size_t *n, size_t *cap, const char *fmt, const char *a, int x)
{
    char b[600];
    int L = a ? snprintf(b, sizeof b, fmt, a, x) : snprintf(b, sizeof b, fmt, x);
    if (L > 0) cat(o, n, cap, b, (size_t)(L < (int)sizeof b ? L : (int)sizeof b - 1));
}

static void sentence_marked(char **o, size_t *n, size_t *cap, const char *text, const SteReport *r, int si, int bold)   /* the sentence, its marked words in bold */
{
    const SteSentence *s = &r->s[si];
    size_t p = s->start, end = s->start + s->len;
    while (p < end) {
        size_t next = end, ml = 0;
        for (int i = 0; bold && i < r->nm; i++) {
            const SteMark *m = &r->m[i];
            if (m->sentence != si || m->rule == STE_LENGTH || m->rule == STE_PARAGRAPH || m->start < p) continue;
            if (m->start < next) { next = m->start; ml = m->len; }
        }
        for (size_t q = p; q < next; q++) cat(o, n, cap, text[q] == '\n' ? " " : text + q, 1);
        if (next >= end) break;
        if (next + ml > end) ml = end - next;
        cat(o, n, cap, "**", 2);
        cat(o, n, cap, text + next, ml);
        cat(o, n, cap, "**", 2);
        p = next + ml;
    }
}

char *ste_report_md(const char *text, const SteReport *r, int max)
{
    size_t cap = 2048, n = 0;
    char *o = malloc(cap);
    o[0] = 0;
    int marked = 0;
    for (int i = 0; i < r->ns; i++) marked += r->s[i].nmarks > 0;
    char head[300];
    snprintf(head, sizeof head, "**Plain language (%s): %d of %d sentence%s keep%s to the rules (%d/100).**", plain_level_name(r->level), r->ns - marked, r->ns, r->ns == 1 ? "" : "s",
             r->ns - marked == 1 ? "s" : "", r->score);
    cat(&o, &n, &cap, head, strlen(head));
    int first = 1;
    for (int k = 0; k < STE_RULES; k++) if (r->count[k]) { catf(&o, &n, &cap, first ? " %s: %d" : " \xC2\xB7 %s: %d", ste_rule_name(k), r->count[k]); first = 0; }
    cat(&o, &n, &cap, "\n", 1);
    if (!marked) { cat(&o, &n, &cap, "\nNothing to look at again.", 26); return o; }
    int shown = 0;
    for (int i = 0; i < r->ns; i++) {
        if (!r->s[i].nmarks) continue;
        if (max && shown >= max) { catf(&o, &n, &cap, "\n...and %d more.", NULL, marked - shown); break; }
        shown++;
        catf(&o, &n, &cap, "\n%d. ", NULL, shown);
        sentence_marked(&o, &n, &cap, text, r, i, 1);
        cat(&o, &n, &cap, " \xE2\x80\x94 *", 6);
        int f = 1;
        for (int k = 0; k < r->nm; k++) if (r->m[k].sentence == i) {
            if (!f) cat(&o, &n, &cap, "; ", 2);
            f = 0;
            cat(&o, &n, &cap, ste_rule_name(r->m[k].rule), strlen(ste_rule_name(r->m[k].rule)));
            cat(&o, &n, &cap, ": ", 2);
            cat(&o, &n, &cap, r->m[k].what, strlen(r->m[k].what));
        }
        cat(&o, &n, &cap, "*\n", 2);
    }
    cat(&o, &n, &cap, "\n(c3code's checks are heuristics: they mark what to look at again.)", 67);
    return o;
}

cJSON *ste_report_json(const char *text, const SteReport *r)
{
    cJSON *o = cJSON_CreateObject(), *a = cJSON_AddArrayToObject(o, "sentences"), *c = cJSON_AddObjectToObject(o, "counts");
    cJSON_AddNumberToObject(o, "score", r->score);
    cJSON_AddStringToObject(o, "level", plain_level_name(r->level));
    cJSON_AddNumberToObject(o, "paragraphs", r->paragraphs);
    int marked = 0;
    for (int k = 0; k < STE_RULES; k++) cJSON_AddNumberToObject(c, ste_rule_name(k), r->count[k]);
    for (int i = 0; i < r->ns; i++) {
        if (!r->s[i].nmarks) continue;
        marked++;
        cJSON *x = cJSON_CreateObject(), *ms = cJSON_AddArrayToObject(x, "marks");
        char *t = malloc(r->s[i].len + 1);
        memcpy(t, text + r->s[i].start, r->s[i].len);
        t[r->s[i].len] = 0;
        cJSON_AddStringToObject(x, "text", t);
        free(t);
        cJSON_AddNumberToObject(x, "words", r->s[i].words);
        cJSON_AddBoolToObject(x, "instruction", r->s[i].instruction);
        for (int k = 0; k < r->nm; k++) if (r->m[k].sentence == i) {
            cJSON *m = cJSON_CreateObject();
            cJSON_AddStringToObject(m, "rule", ste_rule_name(r->m[k].rule));
            cJSON_AddStringToObject(m, "what", r->m[k].what);
            cJSON_AddItemToArray(ms, m);
        }
        cJSON_AddItemToArray(a, x);
    }
    cJSON_AddNumberToObject(o, "total", r->ns);
    cJSON_AddNumberToObject(o, "marked", marked);
    return o;
}

char *ste_handback(const char *text, const SteReport *r, int n)
{
    int idx[16];
    if (n > 16) n = 16;
    int k = ste_worst(r, idx, n);
    if (!k) return NULL;
    size_t cap = 2048, len = 0;
    char *o = malloc(cap);
    o[0] = 0;
    char head[400];
    snprintf(head, sizeof head, "Plain-language check (%s): %d sentence%s in your last reply break%s its rules. Rewrite each one so that it keeps to the rules and means the same. "
             "Reply with the rewritten sentences only, numbered as here. Don't change code, names or numbers.\n", plain_level_name(r->level), k, k == 1 ? "" : "s", k == 1 ? "s" : "");
    cat(&o, &len, &cap, head, strlen(head));
    for (int i = 0; i < k; i++) {
        catf(&o, &len, &cap, "\n%d. \"", NULL, i + 1);
        sentence_marked(&o, &len, &cap, text, r, idx[i], 0);
        cat(&o, &len, &cap, "\" (", 3);
        int f = 1;
        for (int q = 0; q < r->nm; q++) if (r->m[q].sentence == idx[i]) {
            if (!f) cat(&o, &len, &cap, "; ", 2);
            f = 0;
            cat(&o, &len, &cap, ste_rule_name(r->m[q].rule), strlen(ste_rule_name(r->m[q].rule)));
            cat(&o, &len, &cap, ": ", 2);
            cat(&o, &len, &cap, r->m[q].what, strlen(r->m[q].what));
        }
        cat(&o, &len, &cap, ")", 1);
    }
    return o;
}
