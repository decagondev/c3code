/* c3code work: the plain-language mode (see plain_lang.h). The rules are c3code's own paraphrase of the best-known
 * ASD-STE100 rules (Issue 9), in the order they matter most; the official copy is at asd-ste100.org. */
#include "work/plain_lang.h"
#include "platform/platform.h"
#include "cJSON.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

static const char *const k_rules[] = {
    /* light (4) */
    "Keep sentences short: at most 20 words in an instruction, at most 25 in a description.",
    "Put one instruction in a sentence.",
    "Use the active voice: say who or what does the action.",
    "Use one word for one thing, and keep to it: don't change the word for variety.",
    /* standard (10) */
    "Write an instruction as a command that starts with its verb (\"Run the tests.\").",
    "Put a condition before its instruction (\"If the build fails, stop.\").",
    "Keep a paragraph to one topic and at most 6 sentences.",
    "Don't put more than 3 nouns together; break a longer group up with words such as \"of\" and \"for\".",
    "Don't leave words out to be brief: keep \"the\", \"a\" and the verbs.",
    "Use simple, specific words; don't use vague ones (\"appropriate\", \"various\", \"some\", \"etc.\") when you can say what you mean.",
    /* strict (14) */
    "Give each word one meaning only, and use the simple verb (\"use\", not \"utilize\"; \"start\", not \"initiate\").",
    "Use a numbered list for steps, and a list for more than three items.",
    "Don't use contractions (\"do not\", not \"don't\"), and don't use a word ending in \"-ing\" as a verb or an adjective when another form will do.",
    "Give numbers, units and names exactly; say \"about\" only when a value is approximate.",
};
static const int k_count[] = { 0, 4, 10, 14 };

const char *plain_level_name(int l) { return l == PL_LIGHT ? "light" : l == PL_STANDARD ? "standard" : l == PL_STRICT ? "strict" : "off"; }
int plain_level_parse(const char *s)
{
    if (!s) return -1;
    for (int l = PL_OFF; l <= PL_STRICT; l++) {
        const char *a = plain_level_name(l), *b = s;
        while (*a && *b && tolower((unsigned char)*a) == tolower((unsigned char)*b)) a++, b++;
        if (!*a && !*b) return l;
    }
    return -1;
}
const char *plain_level_about(int l)
{
    return l == PL_LIGHT ? "4 rules: short sentences, one instruction each, the active voice, one word for one thing"
         : l == PL_STANDARD ? "10 rules, about 80% of STE: light's, and commands, conditions first, short paragraphs, short noun groups, nothing left out, no vague words"
         : l == PL_STRICT ? "14 rules: standard's, and one meaning a word, lists for steps, no contractions or -ing forms, exact numbers"
         : "off: what you write goes as you wrote it";
}
int plain_rule_count(int l) { return l >= PL_OFF && l <= PL_STRICT ? k_count[l] : 0; }
int plain_level_for(int thread_level, int project_level)
{
    int l = thread_level >= PL_OFF && thread_level <= PL_STRICT ? thread_level : project_level;
    return l >= PL_OFF && l <= PL_STRICT ? l : PL_OFF;
}

int plain_project_load(const char *folder, int *level, char *err, size_t cap)
{
    char p[1400];
    *level = PL_OFF;
    if (err && cap) err[0] = 0;
    snprintf(p, sizeof p, "%s/.c3code/language.json", folder);
    char *s = pl_read_file(p, NULL);
    if (!s) return 0;
    cJSON *o = cJSON_Parse(s);
    free(s);
    const char *v = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(o, "plain"));
    int l = plain_level_parse(v);
    cJSON_Delete(o);
    if (l < 0) { if (err) snprintf(err, cap, ".c3code/language.json: \"plain\" is off, light, standard or strict"); return -1; }
    *level = l;
    return 1;
}

int plain_project_save(const char *folder, int level)
{
    char d[1400], p[1420], s[200];
    snprintf(d, sizeof d, "%s/.c3code", folder);
    pl_make_dir(d);
    snprintf(p, sizeof p, "%s/language.json", d);
    int n = snprintf(s, sizeof s, "{\n  \"plain\": \"%s\"\n}\n", plain_level_name(level));
    return pl_write_file(p, s, (size_t)n);
}

char *plain_rules(int level)
{
    int n = plain_rule_count(level);
    size_t cap = 1200;
    for (int i = 0; i < n; i++) cap += strlen(k_rules[i]) + 8;
    char *o = malloc(cap);
    size_t k = (size_t)snprintf(o, cap, "Plain-language mode (%s). Write the prose you produce (plans, summaries, explanations, questions, commit messages) "
                                "in plain, precise English that a reader can't misread, following these rules (from ASD-STE100 Simplified Technical "
                                "English, paraphrased). Never apply them to code, identifiers, commands, file names, or text you quote.\n", plain_level_name(level));
    for (int i = 0; i < n && k < cap; i++) k += (size_t)snprintf(o + k, cap - k, "%d. %s\n", i + 1, k_rules[i]);
    return o;
}

char *plain_wrap(int level, int full, const char *text)
{
    text = text ? text : "";
    size_t tl = strlen(text);
    if (level <= PL_OFF || level > PL_STRICT) { char *o = malloc(tl + 1); memcpy(o, text, tl + 1); return o; }
    char *rules = full ? plain_rules(level) : NULL, rem[200];
    if (!full) snprintf(rem, sizeof rem, "(Plain-language mode, %s: keep to its rules in your prose, as before; not in code.)\n", plain_level_name(level));
    const char *head = full ? rules : rem;
    size_t cap = strlen(head) + tl + 4;
    char *o = malloc(cap);
    snprintf(o, cap, "%s\n%s", head, text);
    free(rules);
    return o;
}

char *plain_tighten_prompt(int level, const char *text)
{
    if (level <= PL_OFF || level > PL_STRICT) level = PL_STANDARD;
    char *rules = plain_rules(level);
    size_t cap = strlen(rules) + strlen(text ? text : "") + 900;
    char *o = malloc(cap);
    snprintf(o, cap, "Rewrite the request below so that it follows these rules. Keep its meaning exactly: add nothing, leave nothing out, keep "
             "every name, path, number and code span as it is. Don't answer it or carry it out. Reply with the rewritten request only, nothing "
             "before or after it.\n\n%s\nThe request:\n%s", rules, text ? text : "");
    free(rules);
    return o;
}
