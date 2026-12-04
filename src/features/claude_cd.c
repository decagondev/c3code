/* c3code: features/claude_cd.c. Claude Code moved to another folder (roadmap 97): "/cd <folder>" in the message box of a
 * Claude Code thread, or "Move this thread to another folder..." in Ctrl+K ("/cd " in the message box, for the folder),
 * asks the running session to move (set_cwd, its own /cd) and never sends "/cd" as a message. A folder Claude Code hasn't
 * been trusted in is asked about, naming exactly the folder it named; on yes it's asked again, with that trust. A move
 * is the thread's folder from then: saved, and what the sidebar, the Git panel, the terminal and the next resume use
 * (Claude Code moves its transcript with it). A thread whose session isn't running starts it first, resumed. */
#include "app/c3.h"
#include "ui/commands.h"
#include "ui/accessible.h"

void claude_cd(Thread *t, const char *path)
{
    if (!t || !path) return;
    while (*path == ' ' || *path == '\t') path++;
    char p[1024];
    snprintf(p, sizeof p, "%s", path);
    for (size_t n = strlen(p); n && (p[n - 1] == ' ' || p[n - 1] == '\t' || p[n - 1] == '\n' || p[n - 1] == '\r'); n--) p[n - 1] = 0;
    if (!*p) { log_c3(t, "info", "Type the folder after /cd: Claude Code moves there, and the thread with it."); return; }
    if (t->provider != PROV_CLAUDE) return;
    if (!t->session.agent.running && !agent_start(t)) { log_c3(t, "error", "Claude Code didn't move: Claude Code didn't start."); return; }
    if (!turn_set_cwd(&t->tn, p, NULL)) { log_c3(t, "error", "Claude Code didn't move: Claude Code isn't running."); return; }
    char m[1200];
    snprintf(m, sizeof m, "Asking Claude Code to move to %s.", p);
    acc_announce_a(m);
}

static int g_ask_tid; static char g_ask_folder[1024];   /* a folder to ask about, once the line that said it is done */

static void CALLBACK cd_ask_now(HWND h, UINT m, UINT_PTR id, DWORD tk)   /* (asked from the message loop, not from inside the agent's line) */
{
    (void)m; (void)tk;
    KillTimer(h, id);
    Thread *t = thread_by_id(g_ask_tid);
    g_ask_tid = 0;
    if (!t || t->provider != PROV_CLAUDE) return;
    char q[1400], f[1024];
    snprintf(f, sizeof f, "%s", g_ask_folder);
    snprintf(q, sizeof q, "Claude Code hasn't been trusted in this folder:\n\n%s\n\nIts settings, hooks and tools would run there. Trust it, and move this thread there?", f);
    wchar_t *wq = utf8_to_wide(q);
    BOOL yes = MessageBoxW(g_hwnd, wq ? wq : L"", L"c3code: trust a folder", MB_ICONWARNING | MB_YESNO | MB_DEFBUTTON2) == IDYES;
    free(wq);
    if (!yes) { log_c3(t, "info", "Claude Code didn't move: the folder wasn't trusted."); return; }
    if (!turn_set_cwd(&t->tn, f, f)) log_c3(t, "error", "Claude Code didn't move: Claude Code isn't running.");
}

static void cd_answer(void *c, int what, const char *folder)   /* (engine/turn: what Claude Code answered) */
{
    Thread *t = c;
    if (what == CWD_TRUST) {   /* ask, naming exactly the folder it named */
        if (g_ask_tid) return;   /* (one at a time) */
        g_ask_tid = t->id;
        snprintf(g_ask_folder, sizeof g_ask_folder, "%s", folder);
        SetTimer(g_hwnd, 0xCD97, 10, cd_ask_now);
        return;
    }
    if (what != CWD_MOVED) return;
    snprintf(t->folder, sizeof t->folder, "%s", folder);
    if (t == g_cur) { wchar_t *w = utf8_to_wide(folder); SetWindowTextW(g_folder, w ? w : L""); free(w); }
    t->git_repo = FALSE;
    git_refresh(t, TRUE);
    update_controls();
    layout();
    invalidate_chrome();
    save_index();
}

__attribute__((constructor)) static void cd_register(void) { g_claude_cwd = cd_answer; }

static BOOL when_cd(Thread *t) { return t && t->provider == PROV_CLAUDE; }
static void run_cd(Thread *t)   /* "/cd " in the message box, for the folder */
{
    (void)t;
    composer_set("/cd ");
    SetFocus(g_input);
    int L = GetWindowTextLengthW(g_input);
    SendMessageW(g_input, EM_SETSEL, L, L);
}
CMD(k_cmd_claude_cd, 119, L"Move this thread to another folder\x2026", L"Claude Code's own /cd: the session and the thread go there", NULL, NULL, NULL, when_cd, run_cd)
