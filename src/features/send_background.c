/* c3code: features/send_background.c. Sent to the background (roadmap 95): while Claude Code runs a command or a
 * subagent in the foreground (the turn waits on it), Ctrl+K has "Send to background: X", as Claude Code's own Ctrl+B.
 * engine/turn asks it (background_tasks, for that one's tool_use_id) and says the answer in the thread; the task is one
 * of the thread's background tasks from then (roadmap 44: listed, its output, Stop), and its end is said. */
#include "app/c3.h"
#include "ui/commands.h"
#include "ui/accessible.h"

static BOOL when_bg(Thread *t) { return t && t->provider == PROV_CLAUDE && t->session.agent.running && turn_foreground(&t->tn) != NULL; }
static const wchar_t *label_bg(Thread *t)
{
    static wchar_t b[260];
    const AtTask *a = turn_foreground(&t->tn);
    wchar_t *w = utf8_to_wide(a ? a->desc : "");
    _snwprintf(b, 259, L"Send to background: %ls", w && *w ? w : L"what Claude Code is running");
    b[259] = 0;
    free(w);
    return b;
}
static void run_bg(Thread *t)
{
    const AtTask *a = t ? turn_foreground(&t->tn) : NULL;
    char m[300];
    if (!a) return;
    snprintf(m, sizeof m, "Sending it to the background: %s", a->desc);
    if (!turn_background(&t->tn, a->id)) { log_c3(t, "error", "It wasn't sent to the background: Claude Code isn't running it now."); return; }
    acc_announce_a(m);
}

CMD(k_cmd_send_bg, 117, L"Send to background", L"what Claude Code runs now: it goes on with the turn", NULL, label_bg, NULL, when_bg, run_bg)
