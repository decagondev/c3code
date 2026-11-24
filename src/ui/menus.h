/* c3code ui: the menu registry (phase 6). A feature adds its own items to the settings menu, a project's menu or the
 * transcript's menu, from its own file; the menus show the ones that apply. */
#ifndef C3_MENUS_H
#define C3_MENUS_H

typedef enum { MENU_SETTINGS, MENU_PROJECT, MENU_TRANSCRIPT, MENU_COUNT } MenuId;

struct Thread;
typedef struct {                  /* what the menu is about */
    struct Thread *t;             /* the thread (a project's menu: its latest thread; may be NULL) */
    const wchar_t *folder;        /* a project's menu: the project's folder */
    int event;                    /* the transcript's menu: the event under the mouse (-1: none) */
    const char *event_json;       /* ... its log line */
    HWND edit;                    /* ... the transcript */
    POINT pt;                     /* where the menu opened (screen) */
} MenuCtx;

typedef struct MenuItem {
    MenuId menu;
    int order;                    /* the menu inserts ranges of orders at its own places (see each menu) */
    const wchar_t *label;
    const wchar_t *(*label_fn)(const MenuCtx *c);   /* a name that changes, or NULL */
    BOOL (*when)(const MenuCtx *c);                 /* shown when (NULL: always) */
    BOOL (*enabled)(const MenuCtx *c);              /* greyed out unless (NULL: enabled) */
    BOOL (*checked)(const MenuCtx *c);              /* a tick (NULL: none) */
    void (*run)(const MenuCtx *c);
    BOOL (*when_ctx)(const MenuCtx *c, void *ctx);   /* a plugin's item: these take its context */
    void (*run_ctx)(const MenuCtx *c, void *ctx);
    void *ctx;
} MenuItem;

void menu_register(const MenuItem *m);
void menu_unregister(const MenuItem *m);
/* Append the registered items of a menu whose order is in [lo, hi]; their command ids are base + index. */
int menu_append(HMENU m, MenuId id, const MenuCtx *c, UINT base, int lo, int hi);
/* A chosen command id: run its item if it's one of ours. */
BOOL menu_run(MenuId id, UINT cmd, UINT base, const MenuCtx *c);

#define MENU_ITEM(name, ...) \
    static const MenuItem name = { __VA_ARGS__, .ctx = NULL }; \
    __attribute__((constructor)) static void name##_register(void) { menu_register(&name); }

enum { MENU_BASE_SETTINGS = 8100, MENU_BASE_PROJECT = 8200, MENU_BASE_TRANSCRIPT = 8300 };

#endif
