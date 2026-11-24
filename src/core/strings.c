#include "app/c3.h"

/* c3code: core/strings.c. Part of the single translation unit built from src/main.c (see ARCHITECTURE.md). */

/* ---------- string helpers ---------- */

wchar_t *utf8_to_wide_n(const char *s, int len)
{
    int n = MultiByteToWideChar(CP_UTF8, 0, s, len, NULL, 0);
    wchar_t *w = malloc((n + 1) * sizeof(wchar_t));
    if (!w) return NULL;
    if (n > 0) MultiByteToWideChar(CP_UTF8, 0, s, len, w, n);
    w[n > 0 ? n : 0] = 0;
    return w;
}
wchar_t *utf8_to_wide(const char *s) { return utf8_to_wide_n(s, (int)strlen(s)); }

char *wide_to_utf8(const wchar_t *w)
{
    int n = WideCharToMultiByte(CP_UTF8, 0, w, -1, NULL, 0, NULL, NULL);
    if (n <= 0) return NULL;
    char *s = malloc(n);
    WideCharToMultiByte(CP_UTF8, 0, w, -1, s, n, NULL, NULL);
    return s;
}

void utf8_to_wbuf(const char *s, wchar_t *out, int cap)
{
    if (!s) { out[0] = 0; return; }
    int n = MultiByteToWideChar(CP_UTF8, 0, s, -1, out, cap);
    if (n <= 0) out[0] = 0;
    out[cap - 1] = 0;
}

char *xstrdup(const char *s)
{
    size_t n = strlen(s) + 1;
    char *d = malloc(n);
    if (d) memcpy(d, s, n);
    return d;
}

const char *jstr(const cJSON *obj, const char *key)
{
    const cJSON *v = cJSON_GetObjectItemCaseSensitive(obj, key);
    return cJSON_IsString(v) ? v->valuestring : NULL;
}

void first_line(const char *s, char *out, size_t outsz, size_t max)
{
    size_t i = 0;
    if (max >= outsz - 4) max = outsz - 4;
    while (s[i] && s[i] != '\n' && s[i] != '\r' && i < max) i++;
    BOOL cut = s[i] && s[i] != '\n' && s[i] != '\r';
    size_t end = i;
    if (cut) while (end > 0 && ((unsigned char)s[end] & 0xC0) == 0x80) end--;   /* keep whole chars */
    memcpy(out, s, end);
    out[end] = 0;
    if (cut) strcat(out, "\xE2\x80\xA6");
}

long long now_unix(void) { return (long long)time(NULL); }

const wchar_t *path_basename(const wchar_t *p)
{
    const wchar_t *b = p;
    for (const wchar_t *q = p; *q; q++) if ((*q == L'\\' || *q == L'/') && q[1]) b = q + 1;
    return b;
}

void rel_time(long long ts, wchar_t *out, int n)
{
    long long d = now_unix() - ts;
    if (d < 60) _snwprintf(out, n, L"now");
    else if (d < 3600) _snwprintf(out, n, L"%dm", (int)(d / 60));
    else if (d < 86400) _snwprintf(out, n, L"%dh", (int)(d / 3600));
    else if (d < 7 * 86400) _snwprintf(out, n, L"%dd", (int)(d / 86400));
    else _snwprintf(out, n, L"%dw", (int)(d / (7 * 86400)));
    out[n - 1] = 0;
}

/* ---------- the UTF-8 / wide boundary for a thread's text fields (phase 5) ---------- */

const wchar_t *WT(const char *u)   /* a short-lived wide copy, for Windows APIs (a ring of 16: use it right away) */
{
    static wchar_t ring[16][MAX_PATH * 2];
    static int k;
    wchar_t *w = ring[k++ & 15];
    w[0] = 0;
    if (u) MultiByteToWideChar(CP_UTF8, 0, u, -1, w, MAX_PATH * 2);
    w[MAX_PATH * 2 - 1] = 0;
    return w;
}

void u8_set(char *dst, size_t cap, const char *src)   /* copy, cutting only at a character boundary */
{
    if (!cap) return;
    size_t n = src ? strlen(src) : 0;
    if (n >= cap) { n = cap - 1; while (n && ((unsigned char)src[n] & 0xC0) == 0x80) n--; }
    if (n) memcpy(dst, src, n);
    dst[n] = 0;
}

void wset(char *dst, size_t cap, const wchar_t *w)   /* set a UTF-8 field from a wide string */
{
    char *u = wide_to_utf8(w ? w : L"");
    u8_set(dst, cap, u ? u : "");
    free(u);
}

void wsetf(char *dst, size_t cap, const wchar_t *fmt, ...)   /* ... from a wide format */
{
    wchar_t buf[1024];
    va_list ap;
    va_start(ap, fmt);
    _vsnwprintf(buf, 1023, fmt, ap);
    va_end(ap);
    buf[1023] = 0;
    wset(dst, cap, buf);
}

/* ---------- text helpers (they lived in UI and feature files) ---------- */

char *console_to_utf8(const char *s)
{
    if (!s) return xstrdup("");
    if (MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, s, -1, NULL, 0) > 0) return xstrdup(s);
    int n = MultiByteToWideChar(CP_OEMCP, 0, s, -1, NULL, 0);
    wchar_t *w = malloc((n + 1) * sizeof(wchar_t));
    MultiByteToWideChar(CP_OEMCP, 0, s, -1, w, n);
    char *u = wide_to_utf8(w);
    free(w);
    return u ? u : xstrdup("");
}

void md_add(char **b, size_t *l, size_t *c, const char *s) { buf_add(b, l, c, s, strlen(s)); }

void buf_add(char **buf, size_t *len, size_t *cap, const char *s, size_t n)
{
    if (*len + n + 1 > *cap) { *cap = (*len + n + 1) * 2; *buf = realloc(*buf, *cap); }
    memcpy(*buf + *len, s, n);
    *len += n;
    (*buf)[*len] = 0;
}

char *base64_file(const char *path_utf8, size_t *raw_len, const char **media)
{
    wchar_t w[MAX_PATH];
    utf8_to_wbuf(path_utf8, w, MAX_PATH);
    const wchar_t *dot = wcsrchr(w, L'.');
    *media = "image/png";
    if (dot && (!_wcsicmp(dot, L".jpg") || !_wcsicmp(dot, L".jpeg"))) *media = "image/jpeg";
    else if (dot && !_wcsicmp(dot, L".gif")) *media = "image/gif";
    else if (dot && !_wcsicmp(dot, L".webp")) *media = "image/webp";
    size_t n = 0;
    unsigned char *d = (unsigned char *)read_file(w, &n);
    *raw_len = n;
    if (!d) return NULL;
    static const char tbl[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    char *out = malloc((n + 2) / 3 * 4 + 1), *o = out;
    size_t i = 0;
    for (; i + 2 < n; i += 3) {
        *o++ = tbl[d[i] >> 2];
        *o++ = tbl[((d[i] & 3) << 4) | (d[i + 1] >> 4)];
        *o++ = tbl[((d[i + 1] & 15) << 2) | (d[i + 2] >> 6)];
        *o++ = tbl[d[i + 2] & 63];
    }
    if (i < n) {
        *o++ = tbl[d[i] >> 2];
        if (i + 1 < n) {
            *o++ = tbl[((d[i] & 3) << 4) | (d[i + 1] >> 4)];
            *o++ = tbl[(d[i + 1] & 15) << 2];
        } else {
            *o++ = tbl[(d[i] & 3) << 4];
            *o++ = '=';
        }
        *o++ = '=';
    }
    *o = 0;
    free(d);
    return out;
}

void add_lines(char **buf, size_t *len, size_t *cap, const char *text, char prefix, int max_lines)
{
    const char *p = text;
    int lines = 0, total = 0;
    for (const char *q = text; *q; q++) if (*q == '\n') total++;
    if (*text && text[strlen(text) - 1] != '\n') total++;
    while (*p && lines < max_lines) {
        const char *nl = strchr(p, '\n');
        size_t n = nl ? (size_t)(nl - p) : strlen(p);
        if (prefix) buf_add(buf, len, cap, &prefix, 1);
        buf_add(buf, len, cap, p, n);
        buf_add(buf, len, cap, "\n", 1);
        lines++;
        if (!nl) break;
        p = nl + 1;
    }
    if (total > lines) {
        char more[64];
        int k = snprintf(more, sizeof more, "%s\xE2\x80\xA6 %d more line%s\n", prefix ? " " : "",
                         total - lines, total - lines == 1 ? "" : "s");
        buf_add(buf, len, cap, more, (size_t)k);
    }
}
