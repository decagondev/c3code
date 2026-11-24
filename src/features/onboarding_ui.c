/* c3code: features/onboarding_ui.c. Suggested first tasks (work/onboarding): three palette commands, worded for this kind
 * of project, each putting its task in the message box. Commands, not a pop-up menu: typed, found, keyboard all the way. */
#include "app/c3.h"
#include "work/onboarding.h"

static const char *task(Thread *t, int i)
{
    const char *tasks[3];
    starter_tasks(t && t->folder[0] ? project_kind(t->folder) : "", tasks);
    return tasks[i];
}
static const wchar_t *label(Thread *t, int i)
{
    static wchar_t buf[3][240];
    _snwprintf(buf[i], 239, L"Suggested: %ls", WT(task(t, i)));
    buf[i][239] = 0;
    return buf[i];
}
static void use(Thread *t, int i)
{
    composer_set(task(t, i));
    SetFocus(g_input);   /* change it, or send it */
}
static BOOL when(Thread *t) { return t != NULL; }

static const wchar_t *l0(Thread *t) { return label(t, 0); }
static const wchar_t *l1(Thread *t) { return label(t, 1); }
static const wchar_t *l2(Thread *t) { return label(t, 2); }
static void r0(Thread *t) { use(t, 0); }
static void r1(Thread *t) { use(t, 1); }
static void r2(Thread *t) { use(t, 2); }
CMD(k_cmd_suggest0, 6, L"Suggested: explain the project", L"a safe first task: it looks, and changes nothing", NULL, l0, NULL, when, r0)
CMD(k_cmd_suggest1, 7, L"Suggested: find a risky spot", L"a safe first task: it looks, and changes nothing", NULL, l1, NULL, when, r1)
CMD(k_cmd_suggest2, 8, L"Suggested: tests to add", L"a safe first task: it looks, and changes nothing", NULL, l2, NULL, when, r2)
