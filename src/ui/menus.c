#include "app/c3.h"

/* this file's own functions */
static int mitem_cmp(const void *a, const void *b);

/* c3code: ui/menus.c. Part of the single translation unit built from src/main.c (see ARCHITECTURE.md). */

/* ---------- the menu registry (ui/menus.h) ---------- */

static const MenuItem *g_mitems[96];
static int g_nmitems, g_mitems_sorted;
void menu_register(const MenuItem *m) { if (g_nmitems < 96) { g_mitems[g_nmitems++] = m; g_mitems_sorted = 0; } }
void menu_unregister(const MenuItem *m)
{
    for (int i = 0; i < g_nmitems; i++) if (g_mitems[i] == m) { memmove(g_mitems + i, g_mitems + i + 1, (size_t)(g_nmitems - i - 1) * sizeof g_mitems[0]); g_nmitems--; break; }
}
static int mitem_cmp(const void *a, const void *b)
{
    const MenuItem *x = *(const MenuItem *const *)a, *y = *(const MenuItem *const *)b;
    return x->menu != y->menu ? (int)x->menu - (int)y->menu : x->order - y->order;
}

int menu_append(HMENU m, MenuId id, const MenuCtx *c, UINT base, int lo, int hi)
{
    if (!g_mitems_sorted) { qsort(g_mitems, (size_t)g_nmitems, sizeof g_mitems[0], mitem_cmp); g_mitems_sorted = 1; }
    int n = 0;
    for (int i = 0; i < g_nmitems; i++) {
        const MenuItem *it = g_mitems[i];
        if (it->menu != id || it->order < lo || it->order > hi || (it->when && !it->when(c)) || (it->when_ctx && !it->when_ctx(c, it->ctx))) continue;
        UINT flags = MF_STRING | (it->enabled && !it->enabled(c) ? MF_GRAYED : 0) | (it->checked && it->checked(c) ? MF_CHECKED : 0);
        AppendMenuW(m, flags, base + (UINT)i, it->label_fn ? it->label_fn(c) : it->label);
        n++;
    }
    return n;
}

BOOL menu_run(MenuId id, UINT cmd, UINT base, const MenuCtx *c)
{
    if (cmd < base || cmd >= base + (UINT)g_nmitems) return FALSE;
    const MenuItem *it = g_mitems[cmd - base];
    if (it->menu != id) return FALSE;
    if (it->run_ctx) it->run_ctx(c, it->ctx); else if (it->run) it->run(c);
    return TRUE;
}
