/* c3code core: HTTP text handling (see http.h). */
#include "core/http.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int ieq_prefix(const char *s, const char *p) { for (; *p; s++, p++) if (tolower((unsigned char)*s) != tolower((unsigned char)*p)) return 0; return 1; }

int http_parse(const char *buf, size_t len, HttpReq *r)
{
    memset(r, 0, sizeof *r);
    const char *end = NULL;
    for (size_t i = 0; i + 3 < len; i++) if (buf[i] == '\r' && buf[i + 1] == '\n' && buf[i + 2] == '\r' && buf[i + 3] == '\n') { end = buf + i; break; }
    if (!end) return len > 16384 ? -1 : 0;   /* the headers alone may not be huge */
    const char *sp = memchr(buf, ' ', (size_t)(end - buf));
    if (!sp || sp - buf >= (long)sizeof r->method) return -1;
    memcpy(r->method, buf, (size_t)(sp - buf));
    const char *target = sp + 1, *sp2 = memchr(target, ' ', (size_t)(end - target));
    if (!sp2 || (sp2[1] != 'H')) return -1;
    const char *q = memchr(target, '?', (size_t)(sp2 - target));
    size_t plen = (size_t)((q ? q : sp2) - target);
    if (plen >= sizeof r->path) return -1;
    memcpy(r->path, target, plen);
    if (q) { size_t ql = (size_t)(sp2 - q - 1); if (ql >= sizeof r->query) ql = sizeof r->query - 1; memcpy(r->query, q + 1, ql); }
    for (const char *h = memchr(buf, '\n', (size_t)(end - buf)); h && h < end; h = memchr(h, '\n', (size_t)(end - h))) {
        h++;
        const char *eol = memchr(h, '\r', (size_t)(end - h + 1));
        if (!eol) break;
        if (ieq_prefix(h, "content-length:")) r->content_length = (size_t)strtoul(h + 15, NULL, 10);
        else if (ieq_prefix(h, "authorization:")) {
            const char *v = h + 14;
            while (*v == ' ') v++;
            if (ieq_prefix(v, "bearer ")) v += 7;
            size_t n = (size_t)(eol - v);
            if (n < sizeof r->token) { memcpy(r->token, v, n); r->token[n] = 0; }
        } else if (ieq_prefix(h, "host:")) {   /* how the client reached us: links back to the server */
            const char *v = h + 5;
            while (*v == ' ') v++;
            size_t n = (size_t)(eol - v);
            if (n < sizeof r->host) { memcpy(r->host, v, n); r->host[n] = 0; }
        } else if (ieq_prefix(h, "x-c3-token:")) {
            const char *v = h + 11;
            while (*v == ' ') v++;
            size_t n = (size_t)(eol - v);
            if (n < sizeof r->token) { memcpy(r->token, v, n); r->token[n] = 0; }
        }
    }
    if (r->content_length > (1u << 20)) return -1;
    size_t have = len - (size_t)(end + 4 - buf);
    if (have < r->content_length) return 0;
    r->body = end + 4;
    r->body_len = r->content_length;
    return 1;
}

static int hexv(int c) { return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1; }

void http_url_decode(const char *in, size_t n, char *dst, size_t cap)
{
    size_t k = 0;
    for (size_t i = 0; i < n && k + 1 < cap; i++) {
        if (in[i] == '+') dst[k++] = ' ';
        else if (in[i] == '%' && i + 2 < n && hexv(in[i + 1]) >= 0 && hexv(in[i + 2]) >= 0) { dst[k++] = (char)(hexv(in[i + 1]) * 16 + hexv(in[i + 2])); i += 2; }
        else dst[k++] = in[i];
    }
    if (cap) dst[k] = 0;
}

int http_query_get(const char *query, const char *key, char *dst, size_t cap)
{
    size_t kl = strlen(key);
    for (const char *p = query; p && *p; ) {
        const char *amp = strchr(p, '&'), *e = amp ? amp : p + strlen(p);
        if ((size_t)(e - p) > kl && !strncmp(p, key, kl) && p[kl] == '=') { http_url_decode(p + kl + 1, (size_t)(e - p - (long)kl - 1), dst, cap); return 1; }
        if ((size_t)(e - p) == kl && !strncmp(p, key, kl)) { if (cap) dst[0] = 0; return 1; }
        p = amp ? amp + 1 : NULL;
    }
    if (cap) dst[0] = 0;
    return 0;
}

char *http_response(int status, const char *ctype, const char *body, size_t body_len, size_t *out_len)
{
    const char *reason = status == 200 ? "OK" : status == 400 ? "Bad Request" : status == 401 ? "Unauthorized" : status == 404 ? "Not Found" : "Error";
    char head[512];
    int hn = snprintf(head, sizeof head, "HTTP/1.1 %d %s\r\nContent-Type: %s\r\nContent-Length: %zu\r\nCache-Control: no-store\r\n"
                      "X-Content-Type-Options: nosniff\r\nReferrer-Policy: no-referrer\r\nConnection: close\r\n\r\n", status, reason, ctype, body_len);
    char *r = malloc((size_t)hn + body_len + 1);
    memcpy(r, head, (size_t)hn);
    if (body_len) memcpy(r + hn, body, body_len);
    r[hn + body_len] = 0;
    *out_len = (size_t)hn + body_len;
    return r;
}

int http_token_equal(const char *a, const char *b)
{
    size_t la = strlen(a), lb = strlen(b);
    unsigned char d = (unsigned char)(la != lb);
    for (size_t i = 0; i < la && i < lb; i++) d |= (unsigned char)(a[i] ^ b[i]);
    return d == 0 && la > 0;
}

/* ---------- the client side ---------- */

#include "platform/platform.h"

int http_parse_url(const char *url, char *host, size_t hcap, int *port, char *token, size_t tcap)
{
    if (!url || strncmp(url, "http://", 7)) return 0;
    const char *h = url + 7, *e = h;
    while (*e && *e != ':' && *e != '/' && *e != '?') e++;
    size_t n = (size_t)(e - h);
    if (!n || n >= hcap) return 0;
    memcpy(host, h, n);
    host[n] = 0;
    *port = 80;
    if (*e == ':') *port = atoi(e + 1);
    if (token && tcap) {
        token[0] = 0;
        const char *t = strstr(e, "?t=");
        if (!t) t = strstr(e, "&t=");
        if (t) {
            t += 3;
            size_t k = 0;
            while (t[k] && t[k] != '&' && t[k] != '#' && k + 1 < tcap) { token[k] = t[k]; k++; }
            token[k] = 0;
        }
    }
    return *port > 0 && *port < 65536;
}

char *http_request(const char *host, int port, const char *method, const char *path, const char *token, const char *body,
                   int *status, char *err, size_t errcap)
{
    if (status) *status = 0;
    PlSock *s = pl_tcp_connect(host, port, err, errcap);
    if (!s) return NULL;
    size_t bl = body ? strlen(body) : 0;
    char head[1200];
    int hn = snprintf(head, sizeof head, "%s %s HTTP/1.1\r\nHost: %s:%d\r\nConnection: close\r\n%s%s%s"
                      "Content-Type: application/json\r\nContent-Length: %zu\r\n\r\n",
                      method, path, host, port, token && *token ? "Authorization: Bearer " : "", token && *token ? token : "", token && *token ? "\r\n" : "", bl);
    if (hn < 0 || (size_t)hn >= sizeof head || !pl_sock_send(s, head, (size_t)hn) || (bl && !pl_sock_send(s, body, bl))) {
        if (err) snprintf(err, errcap, "the request didn't go through");
        pl_sock_close(s);
        return NULL;
    }
    size_t cap = 65536, len = 0;
    char *buf = malloc(cap + 1);
    for (;;) {   /* until the server closes the connection */
        if (len == cap) { if (cap >= (16u << 20)) break; cap *= 2; buf = realloc(buf, cap + 1); }
        int n = pl_sock_recv(s, buf + len, (int)(cap - len), 15000);
        if (n <= 0) break;
        len += (size_t)n;
    }
    pl_sock_close(s);
    buf[len] = 0;
    const char *sp = strchr(buf, ' '), *bs = strstr(buf, "\r\n\r\n");
    if (strncmp(buf, "HTTP/", 5) || !sp || !bs) { if (err) snprintf(err, errcap, "not an answer from a c3code server"); free(buf); return NULL; }
    if (status) *status = atoi(sp + 1);
    size_t off = (size_t)(bs + 4 - buf);
    memmove(buf, buf + off, len - off + 1);
    return buf;
}

int http_events(const char *host, int port, const char *path, const char *token, unsigned idle_ms,
                int (*on_data)(void *ctx, const char *data), void *ctx, int *status, char *err, size_t errcap)
{
    if (status) *status = 0;
    PlSock *s = pl_tcp_connect(host, port, err, errcap);
    if (!s) return -1;
    char head[1200];
    int hn = snprintf(head, sizeof head, "GET %s HTTP/1.1\r\nHost: %s:%d\r\nAccept: text/event-stream\r\nCache-Control: no-cache\r\n%s%s%s\r\n",
                      path, host, port, token && *token ? "Authorization: Bearer " : "", token && *token ? token : "", token && *token ? "\r\n" : "");
    if (hn < 0 || (size_t)hn >= sizeof head || !pl_sock_send(s, head, (size_t)hn)) { pl_sock_close(s); return -1; }
    size_t cap = 65536, len = 0;
    char *buf = malloc(cap + 1);
    int in_body = 0, rc = 0;
    for (;;) {
        if (len == cap) { if (cap >= (4u << 20)) { rc = -1; break; } cap *= 2; buf = realloc(buf, cap + 1); }
        int n = pl_sock_recv(s, buf + len, (int)(cap - len), idle_ms);
        if (n <= 0) { rc = n == 0 ? 0 : -1; break; }
        for (int k = 0; k < n; k++) if (!buf[len + k]) buf[len + k] = ' ';   /* a stray NUL must not hide what follows */
        len += (size_t)n;
        buf[len] = 0;
        if (!in_body) {   /* the status line and headers first */
            char *bs = strstr(buf, "\r\n\r\n");
            if (!bs) continue;
            const char *sp = strchr(buf, ' ');
            int st = sp ? atoi(sp + 1) : 0;
            if (status) *status = st;
            if (st != 200 || !strstr(buf, "text/event-stream")) { if (err) snprintf(err, errcap, "the server answered %d", st); rc = -1; break; }
            size_t off = (size_t)(bs + 4 - buf);
            memmove(buf, buf + off, len - off + 1);
            len -= off;
            in_body = 1;
        }
        char *ev;
        while ((ev = strstr(buf, "\n\n"))) {   /* each complete event */
            *ev = 0;
            for (char *ln = buf; ln && *ln; ) {
                char *nl = strchr(ln, '\n');
                if (nl) *nl = 0;
                if (!strncmp(ln, "data: ", 6) && !on_data(ctx, ln + 6)) { rc = 1; goto done; }
                ln = nl ? nl + 1 : NULL;
            }
            size_t used = (size_t)(ev + 2 - buf);
            memmove(buf, buf + used, len - used + 1);
            len -= used;
        }
    }
done:
    free(buf);
    pl_sock_close(s);
    return rc;
}
