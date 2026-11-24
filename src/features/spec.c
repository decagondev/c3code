/* c3code: features/spec.c. A living spec per project: SPEC.md, a checklist agents work through and tick off.
 * Open (or create) it, send the agent the next item, or loop through the spec until it's done. */
#include "app/c3.h"

/* the prompts are work/spec_parse's (spec_next_prompt, k_spec_loop_goal), the server's too */

static void cmd_spec_open_run(Thread *t)
{
    if (!t) return;
    wchar_t p[MAX_PATH];
    if (!spec_path(WT(t->folder), p)) {   /* a template to fill in */
        write_text_file(p, k_spec_template);
        if (GetFileAttributesW(p) == INVALID_FILE_ATTRIBUTES) { wcscpy(g_flash, L"Couldn't create SPEC.md"); g_flash_tick = GetTickCount(); return; }
        log_c3(t, "info", "Created SPEC.md: write the goal and the requirements (a checklist), then Ctrl+K > Work on the next spec item.");
    }
    char *u = wide_to_utf8(p);
    pl_open(u);
    free(u);
}
static const wchar_t *cmd_spec_open_label(Thread *t)
{
    static wchar_t lab[120];
    SpecInfo s;
    if (t && spec_read(WT(t->folder), &s)) _snwprintf(lab, 119, L"Project spec (SPEC.md): %d of %d done", s.done, s.total);
    else wcscpy(lab, L"Project spec: create SPEC.md");
    return lab;
}
CMD(k_cmd_spec_open, 54, NULL, L"the goal and a checklist of requirements that agents work through", NULL, cmd_spec_open_label, NULL, NULL, cmd_spec_open_run)

static BOOL cmd_spec_next_when(Thread *t) { SpecInfo s; return t && spec_read(WT(t->folder), &s) && s.next_line; }
static const wchar_t *cmd_spec_next_label(Thread *t)
{
    static wchar_t lab[300];
    SpecInfo s;
    if (t && spec_read(WT(t->folder), &s) && s.next_line) {
        wchar_t w[200];
        utf8_to_wbuf(s.next, w, 200);
        _snwprintf(lab, 299, L"Work on the next spec item (%d of %d done): %ls", s.done, s.total, w);
    } else wcscpy(lab, L"Work on the next spec item");
    return lab;
}
void spec_send_next(Thread *t)   /* also from the remote page (features/remote.c) */
{
    SpecInfo s;
    if (!t || !spec_read(WT(t->folder), &s) || !s.next_line) return;
    char m[1400];
    spec_next_prompt(&s, m, sizeof m);
    if (t->session.busy) { composer_set(m); wcscpy(g_flash, L"The next spec item is in the message box: send it when the turn ends"); g_flash_tick = GetTickCount(); }
    else send_text(t, m, NULL, NULL);
}
static void cmd_spec_next_run(Thread *t) { spec_send_next(t); }
CMD(k_cmd_spec_next, 55, NULL, L"the agent implements it, tests it, and ticks it off in SPEC.md", NULL, cmd_spec_next_label, NULL, cmd_spec_next_when, cmd_spec_next_run)

void spec_loop_start(Thread *t)   /* one item per iteration, fresh each time; done when every item is ticked */
{
    Loop *L = loop_start(LK_CUSTOM, WT(t->folder), t->provider, k_spec_loop_goal, NULL, 30, 3, TRUE, FALSE, L"Spec");
    if (L) { L->spec = TRUE; log_c3(t, "info", "Working through the spec: one item per iteration, until every item in SPEC.md is ticked."); }
}
static void cmd_spec_loop_run(Thread *t) { if (t) spec_loop_start(t); }
CMD(k_cmd_spec_loop, 56, L"Work through the spec (loop)", L"one item per iteration, fresh each time, until every item in SPEC.md is ticked", NULL, NULL, NULL, cmd_spec_next_when, cmd_spec_loop_run)
