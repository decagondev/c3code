#include "app/c3.h"

/* this file's own functions */
static BOOL mi_bookmark_when(const MenuCtx *c);
static const wchar_t *mi_bookmark_label(const MenuCtx *c);
static void mi_bookmark_run(const MenuCtx *c);

/* c3code: features/bookmarks.c. Part of the single translation unit built from src/main.c (see ARCHITECTURE.md). */

/* ---------- bookmarks in a thread ---------- */

BOOL is_bookmarked(const Thread *t, int ev)
{
    for (int i = 0; i < t->nbm; i++) if (t->bookmarks[i] == ev) return TRUE;
    return FALSE;
}

void bookmark_toggle(Thread *t, int ev)
{
    for (int i = 0; i < t->nbm; i++)
        if (t->bookmarks[i] == ev) { memmove(&t->bookmarks[i], &t->bookmarks[i + 1], (size_t)(t->nbm - i - 1) * sizeof(int)); t->nbm--; goto done; }
    if (t->nbm < 64) t->bookmarks[t->nbm++] = ev;
done:
    save_index();
    if (t->view.edit) { scroll_capture(t); thread_render_all(t); }   /* the marker appears / goes */
}

void bookmarks_menu(Thread *t)   /* Ctrl+B: jump to a bookmark */
{
    if (!t) return;
    if (!t->nbm) { wcscpy(g_flash, L"No bookmarks here: right-click a message > Bookmark"); g_flash_tick = GetTickCount(); InvalidateRect(g_hwnd, &g_rc_status, FALSE); return; }
    int n = 0;
    char *storage = NULL, **v = log_lines(t, &n, &storage);
    HMENU m = CreatePopupMenu();
    for (int i = 0; i < t->nbm; i++) {
        int ev = t->bookmarks[i];
        char line[200] = "";
        if (ev < n) {
            cJSON *j = cJSON_Parse(v[ev]);
            const char *tx = j ? jstr(j, "text") : NULL;
            if (!tx && j) {   /* an agent message straight from the CLI */
                const cJSON *blk;
                cJSON_ArrayForEach(blk, jpath(j, "message.content")) if (jstr(blk, "text")) { tx = jstr(blk, "text"); break; }
            }
            first_line(tx ? tx : "(bookmark)", line, sizeof line, 90);
            cJSON_Delete(j);
        }
        wchar_t *w = utf8_to_wide(line);
        AppendMenuW(m, MF_STRING, 1 + i, w && *w ? w : L"(bookmark)");
        free(w);
    }
    free(v);
    free(storage);
    RECT r = g_rc_transcript;
    POINT pt = { r.left + S(40), r.top + S(20) };
    ClientToScreen(g_hwnd, &pt);
    int cmd = TrackPopupMenu(m, TPM_RETURNCMD | TPM_NONOTIFY, pt.x, pt.y, 0, g_hwnd, NULL);
    DestroyMenu(m);
    if (cmd < 1 || cmd > t->nbm || !t->view.edit) return;
    int ev = t->bookmarks[cmd - 1];
    for (int i = 0; i < t->view.nspans; i++)
        if (t->view.spans[i].event >= ev && t->view.spans[i].kind != SPAN_CODE && t->view.spans[i].kind != SPAN_LINK) { scroll_to_cp(t->view.edit, t->view.spans[i].start); break; }
}

/* ---- its menu items (ui/menus.h) ---- */

static BOOL mi_bookmark_when(const MenuCtx *c) { return c->event >= 0; }
static const wchar_t *mi_bookmark_label(const MenuCtx *c) { return is_bookmarked(c->t, c->event) ? L"Remove bookmark" : L"Bookmark this\tCtrl+B to jump"; }
static void mi_bookmark_run(const MenuCtx *c) { bookmark_toggle(c->t, c->event); }
MENU_ITEM(k_mi_bookmark, MENU_TRANSCRIPT, 20, NULL, mi_bookmark_label, mi_bookmark_when, NULL, NULL, mi_bookmark_run)
