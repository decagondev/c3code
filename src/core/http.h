/* c3code core: a small HTTP/1.1 server's text handling (the remote page). Portable C, no platform headers. */
#ifndef C3_HTTP_H
#define C3_HTTP_H
#include <stddef.h>

typedef struct {
    char method[8];
    char path[256];               /* without the query string */
    char query[1024];             /* after "?", still URL-encoded */
    char host[128];               /* the Host header ("" none) */
    char token[96];               /* from "Authorization: Bearer <token>" (or "X-C3-Token") */
    size_t content_length;
    const char *body;             /* inside the buffer given to http_parse */
    size_t body_len;
} HttpReq;

/* 1: a complete request in buf[0..len); 0: not yet (read more); -1: not HTTP, or too big. */
int http_parse(const char *buf, size_t len, HttpReq *r);

void http_url_decode(const char *in, size_t n, char *dst, size_t cap);   /* %41 and + */
int http_query_get(const char *query, const char *key, char *dst, size_t cap);   /* 1 if present (decoded into out) */

/* A whole response (headers and body), new; *out_len its length. */
char *http_response(int status, const char *content_type, const char *body, size_t body_len, size_t *out_len);

int http_token_equal(const char *a, const char *b);   /* compares in constant time (for the access token) */

/* ---------- the client side: one request to a c3code server (the desktop app's remote threads) ---------- */

/* "http://host:8765/?t=TOKEN" -> host, port (80 if none), token ("" if none). 0 if it isn't an http:// address. */
int http_parse_url(const char *url, char *host, size_t hcap, int *port, char *token, size_t tcap);
/* One request (the token as a bearer header; a JSON body for POST); the response body (a new string) and its status.
 * NULL, with err, if the server can't be reached. Reads until the server closes the connection. */
char *http_request(const char *host, int port, const char *method, const char *path, const char *token, const char *body,
                   int *status, char *err, size_t errcap);
/* Server-sent events: GET path and call on_data with each event's data (a line of JSON) until it returns 0, the server
 * closes, or nothing (not even a heartbeat) arrives for idle_ms. 1: stopped by on_data; 0: closed; -1: couldn't connect
 * or not an event stream (*status says what the server answered). */
int http_events(const char *host, int port, const char *path, const char *token, unsigned idle_ms,
                int (*on_data)(void *ctx, const char *data), void *ctx, int *status, char *err, size_t errcap);

#endif
