#include "app/c3.h"

/* this file's own functions */

/* c3code: work/routing.c. Part of the single translation unit built from src/main.c (see ARCHITECTURE.md). */

/* ---------- model routing: the right model for each kind of work ---------- */

const char *route_model(int provider, int role)
{
    char k[8];
    snprintf(k, sizeof k, "%d", provider);
    const char *m = jstr(cJSON_GetObjectItemCaseSensitive(g_routing, k), role == ROLE_QUICK ? "quick" : "deep");
    return m && *m ? m : NULL;
}

/* Put a thread on the routed model for a role (a no-op when routing isn't set for that agent). */
void route_apply(Thread *t, int role, const char *why)
{
    const char *m = route_model(t->provider, role);
    if (!m || !strcmp(t->model_sel, m) || t->local_ep[0]) return;   /* (on a local model: it stays on it) */
    snprintf(t->model_sel, sizeof t->model_sel, "%s", m);
    model_changed(t);
    char line[200];
    snprintf(line, sizeof line, "Model routing: %s for %s.", m, why);
    log_c3(t, "info", line);
}

/* Settings > Model routing: a quick and a deep model per agent. */
/* ---- its commands in the palette (ui/commands.h) ---- */


/* ---- its menu items (ui/menus.h) ---- */

