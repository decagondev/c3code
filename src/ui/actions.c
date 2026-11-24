#include "app/c3.h"

/* A feature's own chip above the message box (offer 6): label, what clicking it does, and data it owns. */
void offer_set(Thread *t, const wchar_t *label, void (*fn)(Thread *t), char *data)
{
    free(t->offer_data);
    t->offer_data = data;
    wcsncpy(t->offer_label, label, 119);
    t->offer_label[119] = 0;
    t->offer_fn = fn;
    t->offer = 6;
    if (t == g_cur) update_attach_ui();
}

/* c3code: ui/actions.c. Part of the single translation unit built from src/main.c (see ARCHITECTURE.md). */

/* ---------- actions ---------- */



/* Send text as the next message of thread t (starts or resumes the session if needed). */
char *ctx_join(const char *ctx, const char *cmd)   /* "cmd\n" + context, split again by send_text */
{
    size_t n = strlen(ctx) + (cmd ? strlen(cmd) : 0) + 2;
    char *b = malloc(n);
    snprintf(b, n, "%s\n%s", cmd ? cmd : "", ctx);
    return b;
}


