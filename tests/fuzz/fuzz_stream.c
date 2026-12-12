/* The agents' stream parsers fuzzed (roadmap 162): lines Claude Code, Codex and the ACP agents send (stream_lines.txt, from
 * the unit tests), each changed a few ways (a byte, a token put in, a cut, a character taken out), through cs_parse,
 * cx_parse and ac_parse. Built with the sanitizers by make fuzz; 2 seconds on one line is a hang and fails the run.
 * ./fuzz_stream [iterations] [lines] (three fixed seeds). */
#define _POSIX_C_SOURCE 200809L
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <signal.h>
#include <unistd.h>
#include "providers/claude_stream.h"
#include "providers/codex_rpc.h"
#include "providers/acp_rpc.h"
static char cur[70000]; static const char *who;
static void on_alarm(int s) { (void)s; fprintf(stderr, "HANG in %s on: %.300s\n", who, cur); _exit(3); }
static char *L[2000]; static int nl;
static const char *muts[] = { "\"", "{", "}", "[", "]", ",", ":", "null", "true", "0", "-1", "1e999", "\"\"", "\\u0000", "\\ud800", "\xC0", "{}", "[]", "\"x\"", "99999999999" };
static void mutate(char *o, size_t cap) {
    const char *b = L[rand() % nl]; size_t n = strlen(b); if (n >= cap / 2) n = cap / 2 - 1; memcpy(o, b, n); o[n] = 0;
    int k = 1 + rand() % 6;
    for (int i = 0; i < k; i++) {
        size_t len = strlen(o); size_t at = len ? (size_t)rand() % len : 0; int op = rand() % 4;
        if (op == 0 && len) { memmove(o + at, o + at + 1, len - at); }                                  /* delete */
        else if (op == 1) { const char *m = muts[rand() % (int)(sizeof muts / sizeof muts[0])]; size_t ml = strlen(m); if (len + ml + 1 < cap) { memmove(o + at + ml, o + at, len - at + 1); memcpy(o + at, m, ml); } }
        else if (op == 2 && len) { o[at] = (char)(rand() % 256 ?: 1); }                                  /* a byte */
        else if (op == 3 && len > 4) { size_t a2 = (size_t)rand() % len; size_t cut = at < a2 ? at : a2; o[cut] = 0; }   /* truncate */
    }
}
int main(int argc, char **argv) {
    signal(SIGALRM, on_alarm);
    long iters = argc > 1 ? atol(argv[1]) : 3000;
    FILE *f = fopen(argc > 2 ? argv[2] : "tests/fuzz/stream_lines.txt", "r");
    if (!f) { fprintf(stderr, "fuzz_stream: no lines\n"); return 2; } static char line[70000]; while (nl < 2000 && fgets(line, sizeof line, f)) { line[strcspn(line, "\n")] = 0; L[nl++] = strdup(line); } fclose(f);
    CxConn cx; memset(&cx, 0, sizeof cx); AcConn ac; memset(&ac, 0, sizeof ac);
    for (int seed = 1; seed <= 3; seed++) { srand((unsigned)seed);
    for (long it = 0; it < iters; it++) {
        mutate(cur, sizeof cur);
        alarm(2);
        who = "cs_parse"; { CsEvent ev[16]; int n = cs_parse(cur, ev, 16); cs_free(ev, n); char u[64]; cs_lifecycle(cur, u, sizeof u); }
        who = "cx_parse"; { CxEvent ev[16]; int n = cx_parse(&cx, cur, ev, 16); cx_free(ev, n); }
        who = "ac_parse"; { AcEvent ev[16]; int n = ac_parse(&ac, cur, "", ev, 16); ac_free(ev, n); }
        alarm(0);
    } }
    printf("fuzz: %ld lines (from %d) through each agent's stream parser, no hang or crash\n", 3 * iters, nl); return 0; }
