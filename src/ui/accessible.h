/* c3code: ui/accessible.h. Screen readers (roadmap 30): what c3code draws itself, given names, roles, states and focus
 * through Active Accessibility (IAccessible, answered on WM_GETOBJECT), which Windows' UI Automation passes on to Narrator,
 * NVDA and JAWS. A window c3code draws describes its items with an AccSource; a standard control gets a name of its own
 * with acc_label; acc_announce says something without moving the focus (a turn ended, an approval waits). */
#ifndef C3_ACCESSIBLE_H
#define C3_ACCESSIBLE_H
#include <windows.h>
#include <oleacc.h>   /* ROLE_SYSTEM_*, STATE_SYSTEM_* */

typedef struct {
    wchar_t name[400], desc[2000], action[48], value[32], keys[48];   /* (desc: room for a timeline) */
    long role, state;   /* ROLE_SYSTEM_*, STATE_SYSTEM_* */
    RECT rc;            /* in the window's client coordinates */
} AccItem;

typedef struct {
    long role;                                   /* the window's own role */
    const wchar_t *(*name)(HWND h);              /* the window's own name */
    int (*count)(HWND h);                        /* its items, now */
    BOOL (*item)(HWND h, int i, AccItem *o);     /* item i (from 0) */
    int (*focus)(HWND h);                        /* the item that has the focus, or -1 */
    int (*hit)(HWND h, POINT client);            /* the item at a point, or -1 */
    BOOL (*act)(HWND h, int i);                  /* item i's default action (it may post, to run after the call) */
    const wchar_t *(*desc)(HWND h);              /* the window's own description (or NULL) */
} AccSource;

LRESULT acc_window(HWND h, WPARAM wp, LPARAM lp, const AccSource *src);   /* on WM_GETOBJECT; 0: not ours (pass it on) */
void acc_event(HWND h, DWORD event, int item);                               /* EVENT_OBJECT_*: item i, or -1 for the window */
void acc_label(HWND h, const wchar_t *prefix, const wchar_t *fixed);         /* a standard control's name: fixed, or prefix + its text */
void acc_list(HWND h, const wchar_t *name, BOOL (*names)(HWND h, int i, AccItem *o));   /* an owner-drawn list box: its name, its items' names and descriptions */
void acc_announce(const wchar_t *text);                                      /* said by a screen reader where it is */
void acc_announce_a(const char *utf8);
void acc_init(void);                                                         /* once g_hwnd exists: the announcer */
const wchar_t *acc_last_announcement(void);
void acc_thread_selected(void);                                              /* the current thread changed: its row and tab, selected */

#endif
