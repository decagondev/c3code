/* c3code: features/share_html.c. A thread as one self-contained web page to share: the conversation (Markdown rendered
 * by text/md_html: code coloured, raw HTML shown but never run, unsafe links dropped), with its own light/dark CSS and
 * no scripts. Only the project folder's name appears, not its path. */
#include "app/c3.h"
#include "text/md_html.h"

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

char *thread_to_html(Thread *t)   /* the page (a new string) */
{
    char *md = thread_to_markdown(t);
    char *body = md ? md_to_html(md, strlen(md)) : NULL;
    free(md);
    char *title = html_escape(t->title), *model = html_escape(t->model_sel[0] ? t->model_sel : t->model[0] ? t->model : "default model");
    const char *f = t->folder, *base = strrchr(f, '\\') ? strrchr(f, '\\') + 1 : strrchr(f, '/') ? strrchr(f, '/') + 1 : f;
    char *proj = html_escape(base), date[40];
    time_t now = time(NULL);
    strftime(date, sizeof date, "%Y-%m-%d", localtime(&now));
    size_t cap = (body ? strlen(body) : 0) + sizeof k_css + 2048;
    char *page = malloc(cap);
    snprintf(page, cap,
             "<!doctype html>\n<html lang=\"en\"><head><meta charset=\"utf-8\"><meta name=\"viewport\" content=\"width=device-width,initial-scale=1\">"
             "<meta name=\"generator\" content=\"c3code %s\"><title>%s</title><style>%s</style></head>\n<body><main>\n"
             "<header><h1>%s</h1><p>%s \xC2\xB7 %s \xC2\xB7 %s \xC2\xB7 %s</p></header>\n%s\n"
             "<footer>Shared from c3code.</footer>\n</main></body></html>\n",
             C3_VERSION, title, k_css, title, k_prov_names_a[t->provider], model, proj, date, body ? body : "<p>(empty)</p>");
    free(body); free(title); free(model); free(proj);
    return page;
}

static void share_thread_html(Thread *t)
{
    wchar_t file[MAX_PATH];
    size_t k = 0;
    for (const wchar_t *p = WT(t->title); *p && k < 80; p++) file[k++] = wcschr(L"\\/:*?\"<>|", *p) ? L'_' : *p;
    file[k] = 0;
    if (!k) wcscpy(file, L"thread");
    wcscat(file, L".html");
    OPENFILENAMEW of = { 0 };
    of.lStructSize = sizeof of;
    of.hwndOwner = g_hwnd;
    of.lpstrFilter = L"Web page (*.html)\0*.html\0All files (*.*)\0*.*\0";
    of.lpstrFile = file;
    of.nMaxFile = MAX_PATH;
    of.lpstrDefExt = L"html";
    of.lpstrTitle = L"Share this thread as a web page";
    of.Flags = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
    if (!GetSaveFileNameW(&of)) return;
    char *page = thread_to_html(t), *f8 = wide_to_utf8(file);
    BOOL ok = page && f8 && pl_write_file(f8, page, strlen(page));
    free(page);
    if (!ok) { MessageBoxW(g_hwnd, L"Couldn't write that file.", APP_TITLE, MB_ICONWARNING | MB_OK); free(f8); return; }
    char msg[MAX_PATH * 3 + 60];
    snprintf(msg, sizeof msg, "Shared as a web page: %s", f8 ? f8 : "");
    log_c3(t, "info", msg);
    free(f8);
    if (!getenv("C3CODE_NO_OPEN")) ShellExecuteW(g_hwnd, L"open", file, NULL, NULL, SW_SHOWNORMAL);   /* see it in the browser */
}

/* ---- its command ---- */

static BOOL cmd_share_when(Thread *t) { return t && t->has_messages; }
static void cmd_share_run(Thread *t) { share_thread_html(t); }
CMD(k_cmd_share, 60, L"Share this thread as a web page\x2026", L"one HTML file: code coloured, no scripts, light and dark", NULL, NULL, NULL, cmd_share_when, cmd_share_run)
