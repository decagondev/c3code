/* c3code: features/share_html.c. A thread as one self-contained web page to share: the conversation (Markdown rendered
 * by text/md_html: code coloured, raw HTML shown but never run, unsafe links dropped), with its own light/dark CSS and
 * no scripts. Only the project folder's name appears, not its path. */
#include "app/c3.h"
#include "work/share_page.h"

char *thread_to_html(Thread *t)   /* the page (a new string): work/share_page's, shared with c3code-server (roadmap 137) */
{
    char *md = thread_to_markdown(t);
    char *page = share_page_html(t->title, k_prov_names_a[t->provider], t->model_sel[0] ? t->model_sel : t->model, t->folder, md, NULL);
    free(md);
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
