/* c3code: features/skill_toggle.c. A Codex skill turned off or on (roadmap 70a): "Turn a Codex skill off or on..." in
 * the command palette lists the thread's Codex skills (its skills/list, roadmap 48), a check by the ones that are on;
 * one chosen is turned the other way (engine/turn: skills/config/write, by its path), what took effect is said in the
 * thread, and the list is asked again. A skill that's off isn't offered in the "/" menu. */
#include "app/c3.h"
#include "ui/commands.h"

static void skill_said(void *thread, const char *name, int ok, int enabled, const char *why)
{
    Thread *t = thread;
    char m[600];
    if (ok) snprintf(m, sizeof m, "Codex turned the skill %s %s.", name, enabled ? "on" : "off: it isn't offered until you turn it on again");
    else snprintf(m, sizeof m, "Codex couldn't turn the skill %s off or on (%.400s).", name, why && *why ? why : "it didn't say why");
    log_c3(t, ok ? "info" : "error", m);
    ev_publish(EV_CHANGED, t->id, NULL, NULL);
}

static BOOL when_skills(Thread *t) { return t && t->provider == PROV_CODEX && t->tn.cmds.skills && t->tn.cmds.n > 0; }
static void run_skills(Thread *t)
{
    HMENU m = CreatePopupMenu();
    for (int i = 0; i < t->tn.cmds.n; i++) {
        const AcCmd *c = &t->tn.cmds.c[i];
        wchar_t line[400];
        wchar_t *nm = utf8_to_wide(c->name), *ds = utf8_to_wide(c->desc);
        _snwprintf(line, 399, L"%ls\t%ls", nm ? nm : L"", ds ? ds : L"");
        line[399] = 0;
        free(nm); free(ds);
        AppendMenuW(m, MF_STRING | (c->off ? 0 : MF_CHECKED), 1 + i, line);
    }
    menu_test_dump(m);
    RECT r;
    GetWindowRect(g_input, &r);
    int cmd = TrackPopupMenu(m, TPM_RETURNCMD | TPM_LEFTALIGN | TPM_BOTTOMALIGN | TPM_NONOTIFY, r.left, r.top - S(4), 0, g_hwnd, NULL);
    DestroyMenu(m);
    if (cmd < 1 || cmd > t->tn.cmds.n) return;
    const AcCmd *c = &t->tn.cmds.c[cmd - 1];
    if (!t->session.agent.running || !turn_skill_set(&t->tn, c->name, c->path, c->off)) log_c3(t, "info", "Codex's session isn't running: send a message first, then turn a skill off or on.");
}
CMD(k_cmd_skill_toggle, 106, L"Turn a Codex skill off or on\x2026", L"its skills, a check by the ones that are on: one chosen goes the other way", NULL, NULL, NULL, when_skills, run_skills)

__attribute__((constructor)) static void skill_toggle_register(void) { g_skill_set_show = skill_said; }
