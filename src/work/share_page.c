/* c3code work: a thread as one self-contained web page (roadmap 137). See share_page.h. */
#include "work/share_page.h"
#include "text/md_html.h"
#include "core/version.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static const char k_css[] =
    ":root{--bg:#fff;--fg:#1f2328;--dim:#59636e;--code:#f6f8fa;--line:#d1d9e0;--acc:#d97757}"
    "@media (prefers-color-scheme:dark){:root{--bg:#16181c;--fg:#dfe2e7;--dim:#9198a1;--code:#1e2127;--line:#30363d}}"
    "body{background:var(--bg);color:var(--fg);font:16px/1.6 system-ui,-apple-system,'Segoe UI',sans-serif;margin:0}"
    "main{max-width:860px;margin:0 auto;padding:32px 20px 64px}header{border-bottom:1px solid var(--line);margin-bottom:24px}"
    "header h1{margin:0 0 4px;font-size:26px}header p{margin:0 0 16px;color:var(--dim);font-size:14px}"
    "h1,h2,h3{line-height:1.3}pre{background:var(--code);border:1px solid var(--line);border-radius:8px;padding:12px 14px;overflow-x:auto;font-size:13.5px}"
    "code{font-family:ui-monospace,'Cascadia Code',Consolas,monospace}:not(pre)>code{background:var(--code);padding:1px 5px;border-radius:5px}"
    "blockquote{border-left:3px solid var(--acc);margin:0;padding:0 14px;color:var(--dim)}table{border-collapse:collapse}"
    "td,th{border:1px solid var(--line);padding:4px 10px}a{color:var(--acc)}footer{color:var(--dim);font-size:13px;margin-top:40px}"
    ".kw{color:#a626a4}.ty{color:#0184bc}.st{color:#50a14f}.nu{color:#986801}.co{color:#8a919a;font-style:italic}.fn{color:#4078f2}"
    ".tg{color:#e45649}.va{color:#c18401}.at{color:#986801}.ad{color:#22863a;background:#e6ffec}.de{color:#b31d28;background:#ffebe9}.hu{color:#0184bc}"
    "@media (prefers-color-scheme:dark){.kw{color:#c678dd}.ty{color:#56b6c2}.st{color:#98c379}.nu{color:#d19a66}.fn{color:#61afef}"
    ".tg{color:#e06c75}.va{color:#e5c07b}.at{color:#d19a66}.ad{color:#a0dca0;background:#12261e}.de{color:#f0a0a5;background:#2a1215}}";

char *share_page_html(const char *title, const char *agent, const char *model, const char *folder, const char *markdown, const char *date)
{
    const char *mdp = markdown ? markdown : "";
    if (!strncmp(mdp, "# ", 2)) {   /* the export's own header ("# title", then "*agent · its folder's whole path · exported ...*"): the page has its own, without the path */
        const char *e1 = strchr(mdp, '\n');
        if (e1 && e1[1] == '\n' && e1[2] == '*') {
            const char *e2 = strchr(e1 + 2, '\n');
            mdp = e2 ? e2 + 1 : "";
            while (*mdp == '\n') mdp++;
        }
    }
    char *body = *mdp ? md_to_html(mdp, strlen(mdp)) : NULL;
    const char *f = folder ? folder : "", *base = f;
    for (const char *c = f; *c; c++) if ((*c == '/' || *c == '\\') && c[1]) base = c + 1;
    char basebuf[400];
    snprintf(basebuf, sizeof basebuf, "%s", base);
    size_t bl = strlen(basebuf);
    while (bl && (basebuf[bl - 1] == '/' || basebuf[bl - 1] == '\\')) basebuf[--bl] = 0;   /* ("C:\proj\": proj) */
    char *et = html_escape(title && *title ? title : "Thread"), *em = html_escape(model && *model ? model : "default model"), *ep = html_escape(basebuf),
         *ea = html_escape(agent && *agent ? agent : "Agent");
    char today[40];
    if (!date || !*date) { time_t now = time(NULL); strftime(today, sizeof today, "%Y-%m-%d", localtime(&now)); }
    else snprintf(today, sizeof today, "%.30s", date);
    char *ed = html_escape(today);
    size_t cap = (body ? strlen(body) : 0) + sizeof k_css + 2 * (et ? strlen(et) : 0) + (em ? strlen(em) : 0) + (ep ? strlen(ep) : 0) + (ea ? strlen(ea) : 0) + 2048;
    char *page = (et && em && ep && ea && ed) ? malloc(cap) : NULL;
    if (page)
        snprintf(page, cap,
                 "<!doctype html>\n<html lang=\"en\"><head><meta charset=\"utf-8\"><meta name=\"viewport\" content=\"width=device-width,initial-scale=1\">"
                 "<meta name=\"generator\" content=\"c3code %s\"><title>%s</title><style>%s</style></head>\n<body><main>\n"
                 "<header><h1>%s</h1><p>%s \xC2\xB7 %s \xC2\xB7 %s \xC2\xB7 %s</p></header>\n%s\n"
                 "<footer>Shared from c3code.</footer>\n</main></body></html>\n",
                 C3_VERSION, et, k_css, et, ea, em, ep, ed, body ? body : "<p>(empty)</p>");
    free(body); free(et); free(em); free(ep); free(ea); free(ed);
    return page;
}

void share_page_file(const char *title, char *out, size_t cap)
{
    if (!cap) return;
    size_t k = 0, chars = 0;
    const unsigned char *p = (const unsigned char *)(title ? title : "");
    while (*p && chars < 80) {
        size_t n = *p < 0x80 ? 1 : (*p & 0xE0) == 0xC0 ? 2 : (*p & 0xF0) == 0xE0 ? 3 : (*p & 0xF8) == 0xF0 ? 4 : 1;
        size_t have = 0;
        while (have < n && p[have]) have++;
        if (have < n) break;   /* (a cut character) */
        if (k + n + 6 >= cap) break;
        if (n == 1 && (strchr("\\/:*?\"<>|", *p) || *p < 0x20)) out[k++] = '_';
        else { memcpy(out + k, p, n); k += n; }
        p += n;
        chars++;
    }
    out[k] = 0;
    if (!k) snprintf(out, cap, "thread");
    size_t l = strlen(out);
    if (l + 6 <= cap) memcpy(out + l, ".html", 6);
}
