/* c3code core: the event bus (see events.h). */
#include "core/events.h"
#include <stddef.h>

#define MAX_LISTENERS 64
static struct { EvKind kind; ev_listener fn; void *ctx; int used; } g_ls[MAX_LISTENERS];

int ev_subscribe(EvKind kind, ev_listener fn, void *ctx)
{
    if (!fn || kind < 0 || kind >= EV_COUNT) return -1;
    for (int i = 0; i < MAX_LISTENERS; i++)
        if (!g_ls[i].used) { g_ls[i].kind = kind; g_ls[i].fn = fn; g_ls[i].ctx = ctx; g_ls[i].used = 1; return i; }
    return -1;
}

void ev_unsubscribe(int id) { if (id >= 0 && id < MAX_LISTENERS) g_ls[id].used = 0; }

void ev_publish(EvKind kind, int thread, const char *text, const void *data)
{
    Event e = { kind, thread, text, data };
    for (int i = 0; i < MAX_LISTENERS; i++)   /* a listener may (un)subscribe while we're here: slots are stable */
        if (g_ls[i].used && g_ls[i].kind == kind) g_ls[i].fn(&e, g_ls[i].ctx);
}
