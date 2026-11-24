/* c3code work: update checks (see update_check.h). */
#include "work/update_check.h"
#include "cJSON.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int update_feed_url(const char *src, char *out, unsigned cap)
{
    if (!src || !*src) return 0;
    if (!strncmp(src, "https://", 8) || !strncmp(src, "http://", 7)) { snprintf(out, cap, "%s", src); return 1; }
    const char *slash = strchr(src, '/');   /* owner/repo */
    if (!slash || slash == src || !slash[1] || strchr(slash + 1, '/')) return 0;
    for (const char *p = src; *p; p++) if (!(isalnum((unsigned char)*p) || *p == '-' || *p == '_' || *p == '.' || *p == '/')) return 0;
    snprintf(out, cap, "https://api.github.com/repos/%s/releases/latest", src);
    return 1;
}

static void cp(char *dst, size_t cap, const char *s) { snprintf(dst, cap, "%s", s ? s : ""); }

int update_parse(const char *json, UpdateInfo *u)
{
    memset(u, 0, sizeof *u);
    cJSON *j = json ? cJSON_Parse(json) : NULL;
    if (!j) return 0;
    const cJSON *tag = cJSON_GetObjectItemCaseSensitive(j, "tag_name");
    if (cJSON_IsString(tag)) {   /* GitHub: the release's tag, notes, and its .exe asset */
        cp(u->version, sizeof u->version, tag->valuestring);
        const cJSON *body = cJSON_GetObjectItemCaseSensitive(j, "body"), *a;
        if (cJSON_IsString(body)) cp(u->notes, sizeof u->notes, body->valuestring);
        cJSON_ArrayForEach(a, cJSON_GetObjectItemCaseSensitive(j, "assets")) {
            const cJSON *name = cJSON_GetObjectItemCaseSensitive(a, "name"), *dl = cJSON_GetObjectItemCaseSensitive(a, "browser_download_url");
            if (!cJSON_IsString(name) || !cJSON_IsString(dl)) continue;
            size_t L = strlen(name->valuestring);
            if (L < 4 || strcmp(name->valuestring + L - 4, ".exe")) continue;
            cp(u->url, sizeof u->url, dl->valuestring);
            const cJSON *dg = cJSON_GetObjectItemCaseSensitive(a, "digest");   /* "sha256:..." */
            if (cJSON_IsString(dg) && !strncmp(dg->valuestring, "sha256:", 7)) cp(u->sha256, sizeof u->sha256, dg->valuestring + 7);
            break;
        }
    } else {   /* a plain feed */
        const cJSON *v = cJSON_GetObjectItemCaseSensitive(j, "version"), *url = cJSON_GetObjectItemCaseSensitive(j, "url"),
                    *n = cJSON_GetObjectItemCaseSensitive(j, "notes"), *h = cJSON_GetObjectItemCaseSensitive(j, "sha256");
        if (cJSON_IsString(v)) cp(u->version, sizeof u->version, v->valuestring);
        if (cJSON_IsString(url)) cp(u->url, sizeof u->url, url->valuestring);
        if (cJSON_IsString(n)) cp(u->notes, sizeof u->notes, n->valuestring);
        if (cJSON_IsString(h)) cp(u->sha256, sizeof u->sha256, h->valuestring);
    }
    cJSON_Delete(j);
    if (strncmp(u->url, "https://", 8) && strncmp(u->url, "http://", 7)) u->url[0] = 0;   /* web addresses only */
    if (strlen(u->sha256) != 64) u->sha256[0] = 0;
    return u->version[0] && u->url[0];
}

int update_newer(const char *a, const char *b)
{
    if (!a || !b) return 0;
    while (*a && !isdigit((unsigned char)*a)) a++;   /* "v0.83" */
    while (*b && !isdigit((unsigned char)*b)) b++;
    while (*a || *b) {
        long x = strtol(a, (char **)&a, 10), y = strtol(b, (char **)&b, 10);
        if (x != y) return x > y;
        if (*a == '.') a++;
        if (*b == '.') b++;
        if (!isdigit((unsigned char)*a) && !isdigit((unsigned char)*b)) break;
    }
    return 0;
}
