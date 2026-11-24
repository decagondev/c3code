/* c3code tui: the event loop (see app.h). */
#include "tui/app.h"
#include "platform/platform.h"
#include "text/wcwidth.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static volatile int g_dirty;
void tui_redraw(void) { g_dirty = 1; }

static void restore(void) { pl_term_close(); }

const char *keys_name(const TermKey *k, char *buf, size_t cap)
{
    static const char *names[] = { "", "", "Enter", "Tab", "Shift+Tab", "Backspace", "Esc", "Up", "Down", "Left", "Right", "Home", "End",
        "PageUp", "PageDown", "Insert", "Delete", "F1", "F2", "F3", "F4", "F5", "F6", "F7", "F8", "F9", "F10", "F11", "F12", "Mouse", "Paste" };
    char base[16];
    if (k->key == K_CHAR) { int n = utf8_put(k->ch, base); base[n] = 0; }
    else snprintf(base, sizeof base, "%s", k->key >= 0 && k->key <= K_PASTE ? names[k->key] : "?");
    snprintf(buf, cap, "%s%s%s%s", k->mods & KM_CTRL ? "Ctrl+" : "", k->mods & KM_ALT ? "Alt+" : "", k->mods & KM_SHIFT && k->key != K_BACKTAB ? "Shift+" : "", base);
    return buf;
}

int tui_run(const TuiHandlers *h)
{
    if (!pl_term_open()) return 1;
    atexit(restore);
    int cols, rows;
    pl_term_size(&cols, &rows);
    Screen *s = screen_new(cols, rows);
    char in[8192];
    size_t len = 0;
    int running = 1, waited = 0;
    unsigned ticks = 0;
    g_dirty = 1;
    while (running) {
        if (g_dirty) {
            g_dirty = 0;
            screen_clear(s, STYLE_PLAIN);
            h->draw(s, h->ctx);
            size_t n;
            char *out = screen_flush(s, &n);
            pl_term_write(out, n);
            free(out);
        }
        int resized = 0;
        int n = pl_term_read(in + len, (int)(sizeof in - len - 1), len ? 30 : 250, &resized);   /* a sequence may be cut: wait briefly */
        if (resized) { pl_term_size(&cols, &rows); screen_resize(s, cols, rows); g_dirty = 1; }
        if (n > 0) { len += (size_t)n; waited = 0; }
        else if (len) waited = 1;   /* nothing more came: what's left is complete as it is */
        while (len && running) {
            TermKey k;
            size_t used = 0;
            int r = keys_decode(in, len, &k, &used);
            if (r == 0 && waited) r = keys_flush(in, len, &k, &used);
            if (r <= 0) break;
            memmove(in, in + used, len - used);
            len -= used;
            if (!h->key(&k, h->ctx)) running = 0;
            free(k.paste);
            g_dirty = 1;
        }
        if (len == sizeof in - 1) len = 0;   /* nonsense: drop it */
        if (n == 0 && !len && h->tick && (++ticks % 1 == 0) && h->tick(h->ctx)) g_dirty = 1;
    }
    screen_free(s);
    pl_term_close();
    return 0;
}
