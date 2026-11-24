#include "app/c3.h"

/* c3code: ui/cursor_questions.c. Part of the single translation unit built from src/main.c (see ARCHITECTURE.md). */

/* ---------- Cursor's questions and plans in the approval bar: captions, clicks, the choices menu ----------
 * The protocol side (q_show, q_answer, q_send) is in providers/acp_cursor.c. */

void q_button(Thread *t, int which)
{
    if (t->session.q_kind == 2) {
        cJSON *out = cJSON_CreateObject();
        if (which == 0) { cJSON_AddStringToObject(out, "outcome", "accepted"); log_c3(t, "info", "Plan approved"); }
        else {
            cJSON_AddStringToObject(out, "outcome", "rejected");
            cJSON_AddStringToObject(out, "reason", "Rejected by the user");
            log_c3(t, "info", "Plan rejected");
        }
        q_send(t, out);
        return;
    }
    const cJSON *q = q_current(t);
    if (!q) return;
    if (which == 2) {   /* skip the whole questionnaire */
        cJSON *out = cJSON_CreateObject();
        cJSON_AddStringToObject(out, "outcome", "skipped");
        log_c3(t, "info", "Question skipped");
        q_send(t, out);
        return;
    }
    const cJSON *opts = cJSON_GetObjectItemCaseSensitive((cJSON *)q, "options");
    int nopt = cJSON_GetArraySize(opts);
    BOOL multi = cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive((cJSON *)q, "allowMultiple"));
    if (!multi && nopt <= 2) {   /* the buttons are the options */
        const char *id = jstr(cJSON_GetArrayItem(opts, which), "id");
        if (id) q_answer(t, &id, 1);
        return;
    }
    /* the list: single choice picks; multiple choice toggles until "Done" */
    for (;;) {
        HMENU m = CreatePopupMenu();
        int i = 0;
        const cJSON *o;
        cJSON_ArrayForEach(o, opts) {
            wchar_t lab[200];
            utf8_to_wbuf(jstr(o, "label") ? jstr(o, "label") : "?", lab, 200);
            BOOL on = FALSE;
            for (int k = 0; k < t->session.q_nsel; k++) if (jstr(o, "id") && !strcmp(t->session.q_sel[k], jstr(o, "id"))) on = TRUE;
            AppendMenuW(m, MF_STRING | (on ? MF_CHECKED : 0), 100 + i, lab);
            i++;
        }
        if (multi) {
            AppendMenuW(m, MF_SEPARATOR, 0, NULL);
            AppendMenuW(m, MF_STRING | (t->session.q_nsel ? 0 : MF_GRAYED), 99, L"Done");
        }
        RECT r;
        GetWindowRect(g_appr_allow, &r);
        SetForegroundWindow(g_hwnd);
        int cmd = TrackPopupMenu(m, TPM_RETURNCMD | TPM_LEFTALIGN | TPM_BOTTOMALIGN | TPM_NONOTIFY, r.left, r.top - S(4), 0, g_hwnd, NULL);
        DestroyMenu(m);
        if (cmd == 99) {
            const char *ids[16];
            for (int k = 0; k < t->session.q_nsel; k++) ids[k] = t->session.q_sel[k];
            q_answer(t, ids, t->session.q_nsel);
            return;
        }
        if (cmd < 100 || cmd >= 100 + nopt) return;   /* closed: still waiting */
        const char *id = jstr(cJSON_GetArrayItem(opts, cmd - 100), "id");
        if (!id) return;
        if (!multi) { q_answer(t, &id, 1); return; }
        int at = -1;
        for (int k = 0; k < t->session.q_nsel; k++) if (!strcmp(t->session.q_sel[k], id)) at = k;
        if (at >= 0) { memmove(t->session.q_sel[at], t->session.q_sel[at + 1], (size_t)(t->session.q_nsel - at - 1) * sizeof t->session.q_sel[0]); t->session.q_nsel--; }
        else if (t->session.q_nsel < 16) snprintf(t->session.q_sel[t->session.q_nsel++], 64, "%s", id);
    }
}

/* Labels for the approval-bar buttons while a question/plan is pending (NULL = hide). */
void q_labels(const Thread *t, const wchar_t **a, const wchar_t **b, const wchar_t **c, wchar_t *buf1, wchar_t *buf2)
{
    if (t->session.q_kind == 2) { *a = L"Approve"; *b = NULL; *c = L"Reject"; return; }
    const cJSON *q = q_current(t);
    const cJSON *opts = cJSON_GetObjectItemCaseSensitive((cJSON *)q, "options");
    int nopt = cJSON_GetArraySize(opts);
    BOOL multi = cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive((cJSON *)q, "allowMultiple"));
    *c = L"Skip";
    if (!multi && nopt >= 1 && nopt <= 2) {
        utf8_to_wbuf(jstr(cJSON_GetArrayItem(opts, 0), "label") ? jstr(cJSON_GetArrayItem(opts, 0), "label") : "?", buf1, 64);
        *a = buf1;
        if (nopt == 2) {
            utf8_to_wbuf(jstr(cJSON_GetArrayItem(opts, 1), "label") ? jstr(cJSON_GetArrayItem(opts, 1), "label") : "?", buf2, 64);
            *b = buf2;
        } else *b = NULL;
    } else {
        *a = L"Choose\x2026";
        *b = NULL;
    }
}
