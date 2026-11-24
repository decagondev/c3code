/* c3code ui: the command registry (phase 6). A feature registers its own commands from its own file; the command
 * palette (Ctrl+K) lists the ones that apply. Adding a feature doesn't touch the palette. */
#ifndef C3_COMMANDS_H
#define C3_COMMANDS_H

struct Thread;
typedef struct Command {
    int order;                                       /* where it sits in the palette (the first few are the suggestions) */
    const wchar_t *label, *sub, *key;                /* the name, a short description, its shortcut (NULL: none) */
    const wchar_t *(*label_fn)(struct Thread *t);    /* a name that changes ("Focus mode" / "Leave focus mode"), or NULL */
    const wchar_t *(*sub_fn)(struct Thread *t);
    BOOL (*when)(struct Thread *t);                  /* show it only when this is true (NULL: always); t may be NULL */
    void (*run)(struct Thread *t);                   /* t: the current thread (may be NULL) */
    /* a command made at run time (a plugin's): these take its context instead of when / run */
    BOOL (*when_ctx)(struct Thread *t, void *ctx);
    void (*run_ctx)(struct Thread *t, void *ctx);
    void *ctx;
} Command;

void cmd_register(const Command *c);
void cmd_unregister(const Command *c);
int cmd_count(void);
const Command *cmd_at(int i);   /* call from a constructor: see CMD() below */

/* CMD(name, ...): define and register a command at start-up, from the feature's own file */
#define CMD(name, ...) \
    static const Command name = { __VA_ARGS__, .ctx = NULL }; \
    __attribute__((constructor)) static void name##_register(void) { cmd_register(&name); }

#endif
