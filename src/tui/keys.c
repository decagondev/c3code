/* c3code tui: terminal input bytes to keys (see keys.h). */
#include "tui/keys.h"
#include "text/wcwidth.h"
#include <stdlib.h>
#include <string.h>

static void blank(TermKey *k) { memset(k, 0, sizeof *k); }

static int csi_mods(int m) { m -= 1; return (m & 1 ? KM_SHIFT : 0) | (m & 2 ? KM_ALT : 0) | (m & 4 ? KM_CTRL : 0); }

static int csi(const char *b, size_t len, TermKey *k, size_t *used)   /* b starts after ESC [ */
{
    if (len && b[0] == '<') {   /* SGR mouse: <btn;x;y M|m */
        size_t i = 1;
        int v[3] = { 0, 0, 0 }, n = 0;
        while (i < len && n < 3) {
            if (b[i] >= '0' && b[i] <= '9') v[n] = v[n] * 10 + (b[i] - '0');
            else if (b[i] == ';') n++;
            else if (b[i] == 'M' || b[i] == 'm') {
                k->key = K_MOUSE;
                k->mx = v[1] - 1;
                k->my = v[2] - 1;
                k->release = b[i] == 'm';
                k->mods = (v[0] & 4 ? KM_SHIFT : 0) | (v[0] & 8 ? KM_ALT : 0) | (v[0] & 16 ? KM_CTRL : 0);
                int btn = v[0] & ~(4 | 8 | 16);
                k->button = btn == 64 ? MBT_WHEEL_UP : btn == 65 ? MBT_WHEEL_DOWN : btn >= 32 ? MBT_MOVE : btn == 1 ? MBT_MIDDLE : btn == 2 ? MBT_RIGHT : MBT_LEFT;
                *used = i + 1;
                return 1;
            } else return -1;
            i++;
        }
        return 0;
    }
    size_t i = 0;
    int p[4] = { 0 }, np = 0;
    while (i < len && ((b[i] >= '0' && b[i] <= '9') || b[i] == ';')) {
        if (b[i] == ';') { if (np < 3) np++; }
        else p[np] = p[np] * 10 + (b[i] - '0');
        i++;
    }
    if (i >= len) return 0;
    char f = b[i];
    *used = i + 1;
    if (f == '~') {
        if (p[0] == 200) {   /* bracketed paste: up to ESC [ 201 ~ */
            const char *end = NULL;
            for (size_t j = i + 1; j + 5 < len + 1 && j + 5 <= len; j++) if (!memcmp(b + j, "\x1b[201~", 6)) { end = b + j; break; }
            if (!end) return 0;
            size_t L = (size_t)(end - (b + i + 1));
            k->key = K_PASTE;
            k->paste = malloc(L + 1);
            memcpy(k->paste, b + i + 1, L);
            k->paste[L] = 0;
            *used = (size_t)(end - b) + 6;
            return 1;
        }
        static const struct { int n, key; } tilde[] = { { 1, K_HOME }, { 2, K_INSERT }, { 3, K_DELETE }, { 4, K_END }, { 5, K_PGUP }, { 6, K_PGDN },
            { 7, K_HOME }, { 8, K_END }, { 11, K_F1 }, { 12, K_F2 }, { 13, K_F3 }, { 14, K_F4 }, { 15, K_F5 }, { 17, K_F6 }, { 18, K_F7 },
            { 19, K_F8 }, { 20, K_F9 }, { 21, K_F10 }, { 23, K_F11 }, { 24, K_F12 } };
        for (size_t t = 0; t < sizeof tilde / sizeof tilde[0]; t++) if (tilde[t].n == p[0]) { k->key = tilde[t].key; break; }
        if (!k->key) return -1;
        if (np >= 1) k->mods = csi_mods(p[1]);
        return 1;
    }
    switch (f) {
    case 'A': k->key = K_UP; break; case 'B': k->key = K_DOWN; break; case 'C': k->key = K_RIGHT; break; case 'D': k->key = K_LEFT; break;
    case 'H': k->key = K_HOME; break; case 'F': k->key = K_END; break; case 'Z': k->key = K_BACKTAB; return 1;
    case 'P': k->key = K_F1; break; case 'Q': k->key = K_F2; break; case 'R': k->key = K_F3; break; case 'S': k->key = K_F4; break;
    default: return -1;
    }
    if (np >= 1) k->mods = csi_mods(p[1]);
    return 1;
}

int keys_decode(const char *buf, size_t len, TermKey *k, size_t *used)
{
    blank(k);
    if (!len) return -1;
    unsigned char c = (unsigned char)buf[0];
    if (c == 0x1b) {
        if (len == 1) return 0;   /* ESC alone, or the start of a sequence: wait a moment */
        if (buf[1] == '[') {
            int r = csi(buf + 2, len - 2, k, used);
            if (r == 1) { *used += 2; return 1; }
            if (r == 0) return 0;
            *used = 2; k->key = K_ESC; return 1;   /* not one we know: ESC, and the rest as typed */
        }
        if (buf[1] == 'O') {   /* SS3: arrows and F1-F4 on some terminals */
            if (len < 3) return 0;
            static const char ss3[] = "ABCDHFPQRS";
            static const int keys[] = { K_UP, K_DOWN, K_RIGHT, K_LEFT, K_HOME, K_END, K_F1, K_F2, K_F3, K_F4 };
            const char *f = strchr(ss3, buf[2]);
            if (f && buf[2]) { k->key = keys[f - ss3]; *used = 3; return 1; }
        }
        size_t u;   /* Alt + a key */
        if (keys_decode(buf + 1, len - 1, k, &u) == 1 && k->key != K_ESC) { k->mods |= KM_ALT; *used = u + 1; return 1; }
        blank(k);
        k->key = K_ESC;
        *used = 1;
        return 1;
    }
    *used = 1;
    if (c == '\r' || c == '\n') { k->key = K_ENTER; return 1; }
    if (c == '\t') { k->key = K_TAB; return 1; }
    if (c == 0x7f || c == 0x08) { k->key = K_BACKSPACE; return 1; }
    if (c == 0) { k->key = K_CHAR; k->ch = ' '; k->mods = KM_CTRL; return 1; }   /* Ctrl+Space */
    if (c < 0x20) { k->key = K_CHAR; k->ch = (uint32_t)('a' + c - 1); k->mods = KM_CTRL; return 1; }   /* Ctrl+A..Z */
    uint32_t cp;
    int n = utf8_next(buf, len, &cp);
    if (n == 1 && c >= 0x80 && len < 4) {   /* maybe a character still arriving */
        int need = (c & 0xE0) == 0xC0 ? 2 : (c & 0xF0) == 0xE0 ? 3 : (c & 0xF8) == 0xF0 ? 4 : 1;
        if ((size_t)need > len) return 0;
    }
    k->key = K_CHAR;
    k->ch = cp;
    *used = (size_t)n;
    return 1;
}

int keys_flush(const char *buf, size_t len, TermKey *k, size_t *used)
{
    blank(k);
    if (!len) return -1;
    if ((unsigned char)buf[0] == 0x1b) { k->key = K_ESC; *used = 1; return 1; }
    k->key = K_CHAR;
    k->ch = 0xFFFD;
    *used = 1;
    return 1;
}
