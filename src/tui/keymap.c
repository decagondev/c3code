/* c3code tui: actions and keys (see keymap.h). */
#include "tui/keymap.h"
#include "text/wcwidth.h"
#include "cJSON.h"
#include <ctype.h>
#include <stdio.h>
#include <string.h>

static const struct { const char *name, *desc, *key; } k_actions[A_COUNT] = {
    { "quit", "Quit", "Ctrl+C" }, { "palette", "All commands", "Ctrl+K" }, { "new_thread", "Start a thread", "Ctrl+N" },
    { "stop", "Stop the turn", "Ctrl+X" }, { "sidebar", "Show or hide the threads", "Ctrl+B" }, { "approval", "Answer the approval", "Ctrl+Y" },
    { "next_waiting", "Next thread that needs you", "Alt+n" }, { "review", "Review the changes", "Ctrl+R" },
    { "prev_thread", "Previous thread", "Alt+Up" }, { "next_thread", "Next thread", "Alt+Down" }, { "focus_next", "Next pane", "Tab" },
    { "focus_prev", "Previous pane", "Shift+Tab" }, { "help", "Keys (this list)", "F1" }, { "spending", "Spending", "Ctrl+S" } };

const char *keymap_name(int a) { return a >= 0 && a < A_COUNT ? k_actions[a].name : ""; }
const char *keymap_describe(int a) { return a >= 0 && a < A_COUNT ? k_actions[a].desc : ""; }
const char *keymap_label(const Keymap *km, int a) { return a >= 0 && a < A_COUNT ? km->label[a] : ""; }

int key_parse(const char *s, TermKey *k)
{
    memset(k, 0, sizeof *k);
    if (!s || !*s) return 0;
    char buf[64];
    snprintf(buf, sizeof buf, "%s", s);
    char *p = buf;
    for (;;) {   /* modifiers first */
        if (!strncmp(p, "Ctrl+", 5)) { k->mods |= KM_CTRL; p += 5; }
        else if (!strncmp(p, "Alt+", 4)) { k->mods |= KM_ALT; p += 4; }
        else if (!strncmp(p, "Shift+", 6)) { k->mods |= KM_SHIFT; p += 6; }
        else break;
    }
    static const struct { const char *n; int key; } named[] = { { "Enter", K_ENTER }, { "Tab", K_TAB }, { "Backspace", K_BACKSPACE },
        { "Esc", K_ESC }, { "Up", K_UP }, { "Down", K_DOWN }, { "Left", K_LEFT }, { "Right", K_RIGHT }, { "Home", K_HOME }, { "End", K_END },
        { "PageUp", K_PGUP }, { "PageDown", K_PGDN }, { "Insert", K_INSERT }, { "Delete", K_DELETE }, { "F1", K_F1 }, { "F2", K_F2 },
        { "F3", K_F3 }, { "F4", K_F4 }, { "F5", K_F5 }, { "F6", K_F6 }, { "F7", K_F7 }, { "F8", K_F8 }, { "F9", K_F9 }, { "F10", K_F10 },
        { "F11", K_F11 }, { "F12", K_F12 } };
    for (size_t i = 0; i < sizeof named / sizeof named[0]; i++) if (!strcmp(p, named[i].n)) {
        k->key = named[i].key;
        if (k->key == K_TAB && (k->mods & KM_SHIFT)) { k->key = K_BACKTAB; k->mods &= ~KM_SHIFT; }
        return 1;
    }
    uint32_t cp;
    int n = utf8_next(p, strlen(p), &cp);
    if (n <= 0 || p[n]) return 0;   /* one character, or a name we know */
    k->key = K_CHAR;
    k->ch = (k->mods & KM_CTRL) && cp < 128 ? (uint32_t)tolower((int)cp) : cp;   /* Ctrl+R and Ctrl+r are the same key */
    if (k->key == K_CHAR && (k->mods & KM_CTRL) && !(k->ch >= 'a' && k->ch <= 'z')) return 0;   /* terminals can't send Ctrl+1 */
    return 1;
}

static int same_key(const TermKey *a, const TermKey *b) { return a->key == b->key && a->mods == b->mods && (a->key != K_CHAR || a->ch == b->ch); }

void keymap_defaults(Keymap *km)
{
    for (int a = 0; a < A_COUNT; a++) { key_parse(k_actions[a].key, &km->key[a]); snprintf(km->label[a], sizeof km->label[a], "%s", k_actions[a].key); }
}

int keymap_load(Keymap *km, const char *json, char *err, unsigned errcap)
{
    if (err && errcap) err[0] = 0;
    cJSON *j = json ? cJSON_Parse(json) : NULL;
    if (!j) { if (err) snprintf(err, errcap, "keys.json isn't valid JSON"); return 0; }
    int ok = 1;
    size_t el = 0;
    cJSON *v;
    cJSON_ArrayForEach(v, j) {
        int a = 0;
        while (a < A_COUNT && strcmp(k_actions[a].name, v->string)) a++;
        TermKey k;
        const char *why = NULL;
        if (a == A_COUNT) why = "no such action";
        else if (!cJSON_IsString(v) || !key_parse(v->valuestring, &k)) why = "not a key c3 knows";
        else for (int b = 0; b < A_COUNT && !why; b++) if (b != a && same_key(&km->key[b], &k)) why = k_actions[b].name;   /* taken */
        if (why) {
            ok = 0;
            if (err && el + 80 < errcap) el += (size_t)snprintf(err + el, errcap - el, "%s%s: %s%s", el ? "; " : "", v->string,
                                                              a < A_COUNT && cJSON_IsString(v) && strcmp(why, "no such action") && strcmp(why, "not a key c3 knows") ? "already used by " : "", why);
            continue;
        }
        km->key[a] = k;
        snprintf(km->label[a], sizeof km->label[a], "%s", v->valuestring);
    }
    cJSON_Delete(j);
    return ok;
}

int keymap_action(const Keymap *km, const TermKey *k)
{
    TermKey t = *k;
    if (t.key == K_CHAR && (t.mods & KM_CTRL) && t.ch < 128) t.ch = (uint32_t)tolower((int)t.ch);
    for (int a = 0; a < A_COUNT; a++) if (same_key(&km->key[a], &t)) return a;
    return -1;
}
