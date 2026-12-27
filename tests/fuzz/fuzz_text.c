/* The text parsers fuzzed (roadmap 162): random text from tricky pieces (a lone hyphen, list marks, fences, UTF-8 and
 * bytes that aren't, URLs, the agents' own words) through each parser that reads what an agent or a person wrote. Built
 * with AddressSanitizer and UndefinedBehaviorSanitizer by make fuzz (part of make test); a call that takes 2 seconds is a
 * hang and fails the run, said with the input. ./fuzz_text [iterations] (three fixed seeds, so a failure repeats). */
#define _POSIX_C_SOURCE 200809L
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <signal.h>
#include <unistd.h>
#include "work/ste_check.h"
#include "work/plain_lang.h"
#include "work/spec_parse.h"
#include "work/triage_parse.h"
#include "work/recipe_parse.h"
#include "work/project_notes.h"
#include "work/race_core.h"
#include "work/review_findings.h"
#include "text/md_html.h"
#include "text/lexer.h"
static const char *cur_name; static char cur_in[4096];
static void on_alarm(int s) { (void)s; fprintf(stderr, "HANG in %s on: ", cur_name); for (char *p = cur_in; *p; p++) fprintf(stderr, (unsigned char)*p < 32 || (unsigned char)*p > 126 ? "\\x%02x" : "%c", (unsigned char)*p); fprintf(stderr, "\n"); _exit(3); }
static const char *tok[] = { "-", "'", "*", "**", "#", "## ", "`", "```", "\n", "\n\n", " ", "  ", "\t", "[", "]", "(", ")", "- [ ] ", "- [x] ", "1. ", ":", "http://", "https://x", "\xE2\x80\x99", "\xC0", "\x80", "\xE2", ".", "e.g.", "!", "?", "\"", "/", "_", "a", "word", "Run", "it", "WINNER: ", "1", "P0", "agent: ", "after: ", "## t: ", "|", ">", "<", "&", "\\", "~~~", "---", "\r", "0", "9", "x.y", "src/a.c", "GOAL DONE", "PROGRESS: ", "{", "}", ";;", "Ticket A: ", "- ", "  - ", "{\"findings\":[", "\"file\":", "\"title\":", "\"line\":", "\"", ",", "]}", "1e99", "-1", "\\u00" };
static void gen(char *o, size_t cap) { size_t n = 0; int k = rand() % 40; o[0] = 0; for (int i = 0; i < k; i++) { const char *t = tok[rand() % (int)(sizeof tok / sizeof tok[0])]; size_t L = strlen(t); if (n + L + 1 >= cap) break; memcpy(o + n, t, L); n += L; o[n] = 0; } }
static void emit(const char *s, size_t n, int t, void *c) { (void)s; (void)n; (void)t; (void)c; }
int main(int argc, char **argv) {
    signal(SIGALRM, on_alarm);
    long iters = argc > 1 ? atol(argv[1]) : 3000;
    for (int seed = 1; seed <= 3; seed++) { srand((unsigned)seed);
    for (long it = 0; it < iters; it++) {
        gen(cur_in, sizeof cur_in);
        alarm(2);
        cur_name = "ste_check"; for (int l = 1; l <= 3; l++) { SteReport r; ste_check(cur_in, l, NULL, &r); ste_report_free(&r); }
        cur_name = "spec_parse"; { SpecInfo si; spec_parse(cur_in, &si); static char items[64][400]; spec_open_items(cur_in, items, 64); }
        cur_name = "triage_split"; { char **o = NULL; int n = triage_split(cur_in, &o); for (int i = 0; i < n; i++) free(o[i]); free(o); }
        cur_name = "triage_results"; { char **o = NULL; int n = triage_results(cur_in, &o); for (int i = 0; i < n; i++) free(o[i]); free(o); }
        cur_name = "recipe_parse"; { Recipe r[8]; int n = recipe_parse(cur_in, r, 8); for (int i = 0; i < n; i++) free(r[i].prompt); }
        cur_name = "notes_parse"; { static char rules[16][NOTES_RULE]; notes_parse(cur_in, rules, 16); }
        cur_name = "race_parse_winner"; { const char *why; race_parse_winner(cur_in, 3, &why); }
        cur_name = "rf_parse"; { RfReview r; rf_parse(cur_in, &r); rf_sort(&r); cJSON *j = rf_to_json(&r); RfReview b; rf_from_json(j, &b); rf_free(&b); cJSON_Delete(j); rf_free(&r); }
        cur_name = "md_to_html"; { char *h = md_to_html(cur_in, strlen(cur_in)); free(h); }
        cur_name = "hl_lex"; { static const char *langs[] = { "c", "py", "js", "sh", "json", "md", "rust", "go", "html", "css" }; for (int i = 0; i < 10; i++) hl_lex(langs[i], strlen(langs[i]), cur_in, strlen(cur_in), emit, NULL); }
        alarm(0);
    } }
    printf("fuzz: %ld texts through each text parser, no hang or crash\n", 3 * iters); return 0; }
