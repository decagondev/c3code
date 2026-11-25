/* c3code: features/agent_say_ui.c. What the agents say while they work that isn't the reply, said (roadmap 43a;
 * work/agent_say words it, engine/turn passes it on): an action auto mode, a rule, the mode or a hook refused; a change
 * of model and why; the agents' notices and warnings; and a session that couldn't be saved, which can't be resumed, as
 * something that needs you. */
#include "app/c3.h"
#include "work/agent_say.h"

static void said_show(void *thread, int kind, const char *text)
{
    Thread *t = thread;
    if (kind == AS_WARNING) {
        char m[800];
        snprintf(m, sizeof m, "%s warns: %s", k_prov_names_a[t->provider], text);
        log_c3(t, "info", m);
        return;
    }
    log_c3(t, kind == AS_REFUSED || kind == AS_LOST ? "error" : "info", text);
    if (kind == AS_LOST && !t->session_lost) { t->session_lost = 1; inbox_changed(); acc_announce_a(text); }
}

__attribute__((constructor)) static void agent_say_register(void) { g_said_show = said_show; }
