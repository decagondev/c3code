/* c3code: the HTTP request parser fuzzed (roadmap 164). What anyone who reaches c3code-server's port (or the desktop's
 * remote threads) can send before a token is checked: http_parse, then the query string read and decoded. Random
 * requests built from tricky pieces, each also cut at every length a read could stop at, under the sanitizers.
 * Built and run by make fuzz (make test runs it first). A crash or a sanitizer report is a failure. */
#include "core/http.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static unsigned long long g_s;
static long g_st[3];
static unsigned rnd(void) { g_s = g_s * 6364136223846793005ULL + 1442695040888963407ULL; return (unsigned)(g_s >> 33); }

static const char *const k_pieces[] = {
    "GET ", "POST ", "PUT ", "LONGMETHOD ", " ", "  ", "/", "/api/thread", "/api/send", "?", "?id=1", "&", "=", "t=", "%", "%4", "%41",
    "%zz", "%00", "+", "#", " HTTP/1.1", " HTTP/1.0", " H", " X", "\r\n", "\n", "\r", "\r\n\r\n", "Host: ", "host:", "Content-Length: ",
    "content-length:", "0", "5", "-1", "99999999999999999999", "1048577", "Authorization: Bearer ", "authorization:", "bearer ",
    "X-C3-Token: ", "abc", "{\"id\":1}", "\xff\xfe", "\xc3\xa9", "\x00", ":", "a", "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa",
};

static size_t build(char *b, size_t cap)
{
    size_t n = 0;
    int parts = 1 + (int)(rnd() % 40);
    if (rnd() % 3) { const char *st = rnd() % 2 ? "GET /api/thread?id=1&t=x HTTP/1.1\r\n" : "POST /api/send HTTP/1.1\r\nContent-Length: 8\r\n"; size_t l = strlen(st); memcpy(b, st, l); n = l; }
    for (int i = 0; i < parts && n + 64 < cap; i++) {
        unsigned k = rnd() % (sizeof k_pieces / sizeof *k_pieces);
        const char *p = k_pieces[k];
        size_t l = k == 47 ? 1 : strlen(p);   /* "\x00": one NUL byte */
        if (rnd() % 9 == 0) { size_t rep = 1 + rnd() % 400; for (size_t r = 0; r < rep && n + l + 64 < cap; r++) { memcpy(b + n, p, l); n += l; } }
        else { memcpy(b + n, p, l); n += l; }
    }
    if (rnd() % 2) { memcpy(b + n, "\r\n\r\n", 4); n += 4; }
    return n;
}

int main(int argc, char **argv)
{
    int runs = argc > 1 ? atoi(argv[1]) : 3000;
    static const unsigned long long seeds[] = { 1, 7, 2026 };
    static char buf[1 << 17];
    long total = 0;
    for (int s = 0; s < 3; s++) {
        g_s = seeds[s];
        for (int i = 0; i < runs; i++) {
            size_t n = build(buf, sizeof buf - 1);
            for (size_t cut = 0; cut <= n; cut += (n > 512 ? 1 + n / 128 : 1)) {   /* a read can stop anywhere */
                char *c = malloc(cut ? cut : 1);   /* exactly the bytes read: the sanitizer sees any read past them */
                memcpy(c, buf, cut);
                HttpReq r;
                int st = http_parse(c, cut, &r);
                g_st[st + 1]++;
                if (st == 1) {
                    if (r.body_len && (r.body < c || r.body + r.body_len > c + cut)) { fprintf(stderr, "fuzz_http: a body outside what was read (seed %llu, run %d)\n", seeds[s], i); return 1; }
                    char v[256];
                    static const char *const keys[] = { "id", "t", "q", "n", "" };
                    for (int k = 0; k < 5; k++) http_query_get(r.query, keys[k], v, sizeof v);
                    http_query_get(r.query, "id", v, 1);
                    http_url_decode(r.query, strlen(r.query), v, sizeof v);
                    http_token_equal(r.token, "servertesttoken");
                }
                free(c);
                total++;
            }
        }
    }
    printf("fuzz_http: %ld requests and parts of requests (%ld whole, %ld refused), no crash\n", total, g_st[2], g_st[0]);
    return 0;
}
