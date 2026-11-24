#include "app/c3.h"

/* this file's own functions */
static void q_show(Thread *t);
static void cursor_todos_event(Thread *t, const cJSON *todos, const char *title);
static BOOL cursor_extension(Thread *t, const char *method, const cJSON *id, const cJSON *params);

/* c3code: providers/acp_cursor.c. Part of the single translation unit built from src/main.c (see ARCHITECTURE.md). */

/* ---------- Cursor's ACP extensions ----------
 * Blocking: cursor/ask_question (multiple choice), cursor/create_plan (approve a plan) — shown in the
 * approval bar, answered later (non-modal, like permissions). Notifications: cursor/update_todos,
 * cursor/task, cursor/generate_image — shown in the transcript. */

void q_clear(Thread *t)
{
    t->session.q_kind = t->session.q_index = t->session.q_nsel = 0;
    if (t->session.q_params) { cJSON_Delete(t->session.q_params); t->session.q_params = NULL; }
    if (t->session.q_answers) { cJSON_Delete(t->session.q_answers); t->session.q_answers = NULL; }
}

const cJSON *q_current(const Thread *t)
{
    return cJSON_GetArrayItem(cJSON_GetObjectItemCaseSensitive(t->session.q_params, "questions"), t->session.q_index);
}

/* Show the current question in the approval bar (or finish if there are no more). */
static void q_show(Thread *t)
{
    const cJSON *q = q_current(t);
    free(t->session.approval_text);
    char line[600];
    BOOL multi = cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive((cJSON *)q, "allowMultiple"));
    snprintf(line, sizeof line, "%s%s", q && jstr(q, "prompt") ? jstr(q, "prompt") : "", multi ? "   (choose any)" : "");
    t->session.approval_text = xstrdup(line);
    t->session.q_nsel = 0;
    char info[700];
    snprintf(info, sizeof info, "Question: %s", line);
    log_c3(t, "info", info);
    ev_publish(EV_APPROVAL, t->id, NULL, NULL);
}

void q_send(Thread *t, cJSON *outcome)
{
    cJSON *r = cJSON_CreateObject();
    cJSON_AddItemToObject(r, "outcome", outcome);
    acp_respond(t, t->session.approval_id, r);
    cJSON_Delete(t->session.approval_id);
    t->session.approval_id = NULL;
    q_clear(t);
    ev_publish(EV_APPROVAL, t->id, NULL, NULL);
}

/* Record the answer to the current question; move on, or send all answers. */
void q_answer(Thread *t, const char **ids, int n)
{
    const cJSON *q = q_current(t);
    if (!t->session.q_answers) t->session.q_answers = cJSON_CreateArray();
    cJSON *a = cJSON_CreateObject(), *sel = cJSON_CreateArray();
    cJSON_AddStringToObject(a, "questionId", q && jstr(q, "id") ? jstr(q, "id") : "");
    char said[600] = "";
    for (int i = 0; i < n; i++) {
        cJSON_AddItemToArray(sel, cJSON_CreateString(ids[i]));
        const cJSON *o;   /* the label, for the transcript */
        cJSON_ArrayForEach(o, cJSON_GetObjectItemCaseSensitive((cJSON *)q, "options"))
            if (jstr(o, "id") && !strcmp(jstr(o, "id"), ids[i]) && jstr(o, "label")) {
                size_t L = strlen(said);
                snprintf(said + L, sizeof said - L, "%s%s", L ? ", " : "", jstr(o, "label"));
            }
    }
    cJSON_AddItemToObject(a, "selectedOptionIds", sel);
    cJSON_AddItemToArray(t->session.q_answers, a);
    char info[700];
    snprintf(info, sizeof info, "You answered: %s", said[0] ? said : "(nothing)");
    log_c3(t, "info", info);
    t->session.q_index++;
    if (q_current(t)) { q_show(t); return; }
    cJSON *out = cJSON_CreateObject();
    cJSON_AddStringToObject(out, "outcome", "answered");
    cJSON_AddItemToObject(out, "answers", t->session.q_answers);
    t->session.q_answers = NULL;
    q_send(t, out);
}

/* Approval-bar buttons while a Cursor question/plan is pending. Plans: 0 approve, 2 reject.
 * Questions with <= 2 options (single choice): 0/1 pick an option, 2 skips; otherwise 0 opens the list. */
static void cursor_todos_event(Thread *t, const cJSON *todos, const char *title)
{
    if (!cJSON_GetArraySize(todos)) return;
    cJSON *o = c3_event("plan", title ? title : "");
    cJSON *entries = cJSON_CreateArray();
    const cJSON *e;
    cJSON_ArrayForEach(e, todos) {   /* "cancelled" shows as not done */
        cJSON *x = cJSON_CreateObject();
        cJSON_AddStringToObject(x, "content", jstr(e, "content") ? jstr(e, "content") : "");
        const char *st = jstr(e, "status");
        cJSON_AddStringToObject(x, "status", st && strcmp(st, "cancelled") ? st : "pending");
        cJSON_AddItemToArray(entries, x);
    }
    cJSON_AddItemToObject(o, "entries", entries);
    emit_c3(t, o);
}

/* Returns TRUE if the request/notification was a Cursor extension we handled. */
static BOOL cursor_extension(Thread *t, const char *method, const cJSON *id, const cJSON *params)
{
    if (strncmp(method, "cursor/", 7)) return FALSE;
    if (!strcmp(method, "cursor/ask_question") && id) {
        acp_thought_flush(t);
        ev_publish(EV_STREAM, t->id, "commit", NULL);
        if (t->session.approval_id) cJSON_Delete(t->session.approval_id);
        q_clear(t);
        t->session.approval_id = cJSON_Duplicate(id, 1);
        t->session.approval_file = FALSE;
        t->session.q_kind = 1;
        t->session.q_params = cJSON_Duplicate(params, 1);
        if (!q_current(t)) {   /* no questions: nothing to ask */
            cJSON *out = cJSON_CreateObject();
            cJSON_AddStringToObject(out, "outcome", "skipped");
            q_send(t, out);
            return TRUE;
        }
        ev_publish(EV_ATTENTION, t->id, "has a question", jstr(q_current(t), "prompt") ? jstr(q_current(t), "prompt") : "");
        q_show(t);
        return TRUE;
    }
    if (!strcmp(method, "cursor/create_plan") && id) {
        acp_thought_flush(t);
        ev_publish(EV_STREAM, t->id, "commit", NULL);
        /* the plan goes into the transcript: name, overview, the plan itself, its to-dos */
        char *b = NULL;
        size_t l = 0, c = 0;
        const char *nm = jstr(params, "name"), *ov = jstr(params, "overview"), *pl = jstr(params, "plan");
        if (nm) { buf_add(&b, &l, &c, "**Plan: ", 8); buf_add(&b, &l, &c, nm, strlen(nm)); buf_add(&b, &l, &c, "**\n\n", 4); }
        if (ov) { buf_add(&b, &l, &c, ov, strlen(ov)); buf_add(&b, &l, &c, "\n\n", 2); }
        if (pl) buf_add(&b, &l, &c, pl, strlen(pl));
        if (b) { emit_c3(t, c3_event("text", b)); free(b); }
        const cJSON *ph, *phases = cJSON_GetObjectItemCaseSensitive(params, "phases");
        if (cJSON_GetArraySize(phases)) cJSON_ArrayForEach(ph, phases) cursor_todos_event(t, cJSON_GetObjectItemCaseSensitive(ph, "todos"), jstr(ph, "name"));
        else cursor_todos_event(t, cJSON_GetObjectItemCaseSensitive(params, "todos"), NULL);
        if (t->session.approval_id) cJSON_Delete(t->session.approval_id);
        q_clear(t);
        t->session.approval_id = cJSON_Duplicate(id, 1);
        t->session.approval_file = FALSE;
        t->session.q_kind = 2;
        free(t->session.approval_text);
        t->session.approval_text = xstrdup(nm ? nm : "the plan above");
        log_c3(t, "info", "Waiting for you to approve or reject the plan");
        ev_publish(EV_ATTENTION, t->id, "needs plan approval", nm ? nm : "");
        ev_publish(EV_APPROVAL, t->id, NULL, NULL);
        return TRUE;
    }
    if (!strcmp(method, "cursor/update_todos")) {
        if (t->session.acp.plan) cJSON_Delete(t->session.acp.plan);   /* shown once, at the end of the turn, like ACP plans */
        t->session.acp.plan = cJSON_CreateArray();
        const cJSON *e;
        cJSON_ArrayForEach(e, cJSON_GetObjectItemCaseSensitive(params, "todos")) {
            cJSON *x = cJSON_CreateObject();
            const char *st = jstr(e, "status");
            cJSON_AddStringToObject(x, "content", jstr(e, "content") ? jstr(e, "content") : "");
            cJSON_AddStringToObject(x, "status", st && strcmp(st, "cancelled") ? st : "pending");
            cJSON_AddItemToArray(t->session.acp.plan, x);
        }
        t->session.acp.plan_dirty = TRUE;
        if (id) {   /* documented as a notification; answer if it was sent as a request */
            cJSON *out = cJSON_CreateObject(), *r = cJSON_CreateObject();
            cJSON_AddStringToObject(out, "outcome", "accepted");
            cJSON_AddItemToObject(out, "todos", cJSON_Duplicate(cJSON_GetObjectItemCaseSensitive(params, "todos"), 1));
            cJSON_AddItemToObject(r, "outcome", out);
            acp_respond(t, id, r);
        }
        return TRUE;
    }
    if (!strcmp(method, "cursor/task")) {
        const char *d = jstr(params, "description");
        const cJSON *ms = cJSON_GetObjectItemCaseSensitive(params, "durationMs");
        char line[400];
        if (cJSON_IsNumber(ms)) snprintf(line, sizeof line, "Sub-agent finished: %s (%.1fs)", d ? d : "task", ms->valuedouble / 1000.0);
        else snprintf(line, sizeof line, "Sub-agent: %s", d ? d : "task");
        log_c3(t, "info", line);
        if (id) {
            cJSON *out = cJSON_CreateObject(), *r = cJSON_CreateObject();
            cJSON_AddStringToObject(out, "outcome", "completed");
            cJSON_AddItemToObject(r, "outcome", out);
            acp_respond(t, id, r);
        }
        return TRUE;
    }
    if (!strcmp(method, "cursor/generate_image")) {
        const char *d = jstr(params, "description"), *fp = jstr(params, "filePath");
        cJSON *o = c3_event("tool", "");
        cJSON_AddStringToObject(o, "name", "Image");
        cJSON_AddStringToObject(o, "detail", fp ? fp : d ? d : "");
        emit_c3(t, o);
        if (id) {   /* we can't generate images ourselves */
            cJSON *out = cJSON_CreateObject(), *r = cJSON_CreateObject();
            cJSON_AddStringToObject(out, "outcome", "rejected");
            cJSON_AddStringToObject(out, "reason", "c3code can't generate images");
            cJSON_AddItemToObject(r, "outcome", out);
            acp_respond(t, id, r);
        }
        return TRUE;
    }
    if (id) acp_respond_error(t, id, -32601, "Method not supported by c3code");
    return TRUE;
}

/* The agent's notifications: how each looks (its session's updates: the reply, tools, plans, modes; Cursor's own). Presentation
 * only: the protocol is the turn engine's (engine/turn), the desktop's side of it in providers/acp_engine.c. */
static void acp_present_j(Thread *t, const char *method, const cJSON *params)
{
    if (!strcmp(method, "session/update")) acp_on_update(t, cJSON_GetObjectItemCaseSensitive(params, "update"));
    else cursor_extension(t, method, NULL, params);
}

void acp_present(Thread *t, const char *line)   /* a raw line: shown, if it's a notification */
{
    cJSON *j = cJSON_Parse(line);
    if (!j) return;
    const char *method = jstr(j, "method");
    if (method && !cJSON_GetObjectItemCaseSensitive(j, "id")) acp_present_j(t, method, cJSON_GetObjectItemCaseSensitive(j, "params"));
    cJSON_Delete(j);
}

int acp_cursor_request(Thread *t, const char *line)   /* the agent asks something the engine doesn't own: 1 if this answers it */
{
    cJSON *j = cJSON_Parse(line);
    if (!j) return 0;
    int took = cursor_extension(t, jstr(j, "method"), cJSON_GetObjectItemCaseSensitive(j, "id"), cJSON_GetObjectItemCaseSensitive(j, "params"));
    cJSON_Delete(j);
    return took;
}

