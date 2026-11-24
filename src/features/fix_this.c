#include "app/c3.h"

/* this file's own functions */
static char *mi_fix_msg(const MenuCtx *c);
static BOOL mi_fix_when(const MenuCtx *c);
static void mi_fix_run(const MenuCtx *c);

/* c3code: features/fix_this.c. Part of the single translation unit built from src/main.c (see ARCHITECTURE.md). */

/* ---------- "Ask the agent to fix this" (errors, failed tools and commands) ---------- */

char *fix_message(const cJSON *j)
{
    const char *c3 = jstr(j, "c3"), *text = jstr(j, "text");
    if (!c3) return NULL;
    BOOL err = !strcmp(c3, "error") || (!strcmp(c3, "tool_result") && cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive((cJSON *)j, "error")));
    const cJSON *ex = cJSON_GetObjectItemCaseSensitive((cJSON *)j, "exit");
    BOOL shell_fail = !strcmp(c3, "shell") && cJSON_IsNumber(ex) && ex->valueint != 0;
    if (!err && !shell_fail) return NULL;
    const char *body = text ? text : "";
    if (shell_fail) {   /* the end of long output is what matters */
        int lines = 0;
        for (const char *q = body + strlen(body); q > body; q--) if (q[-1] == '\n' && ++lines >= 80) { body = q; break; }
    }
    size_t cap = strlen(body) + 600;
    char *m = malloc(cap);
    if (shell_fail) snprintf(m, cap, "This command failed (exit code %d):\n`%s`\n```\n%s\n```\nPlease find the cause and fix it.", ex->valueint, jstr(j, "cmd") ? jstr(j, "cmd") : "", body);
    else snprintf(m, cap, "This error came up:\n```\n%s\n```\nPlease find the cause and fix it.", body);
    return m;
}

/* ---- its menu items (ui/menus.h) ---- */

static char *mi_fix_msg(const MenuCtx *c)
{
    cJSON *j = c->event_json ? cJSON_Parse(c->event_json) : NULL;
    char *m = j ? fix_message(j) : NULL;
    cJSON_Delete(j);
    return m;
}
static BOOL mi_fix_when(const MenuCtx *c) { char *m = mi_fix_msg(c); BOOL yes = m != NULL; free(m); return yes; }
static void mi_fix_run(const MenuCtx *c)
{
    char *m = mi_fix_msg(c);
    if (!m) return;
    if (c->t->session.busy) { composer_set(m); wcscpy(g_flash, L"Ready in the message box: send it when the turn ends"); g_flash_tick = GetTickCount(); }
    else send_text(c->t, m, NULL, NULL);
    free(m);
}
MENU_ITEM(k_mi_fix, MENU_TRANSCRIPT, 10, L"Ask the agent to fix this", NULL, mi_fix_when, NULL, NULL, mi_fix_run)
