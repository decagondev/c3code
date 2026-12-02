/* c3code: features/side_question.c. A question on the side (roadmap 87a): "/btw" and a question in the message box, or
 * "Ask Claude Code on the side..." in Ctrl+K. Claude Code answers it from the conversation, with no tools, while it works
 * or between turns, and neither the question nor the answer becomes part of the conversation (its side_question, what
 * its own /btw sends). The thread shows both, set apart ("On the side"); a second question waits for the first. */
#include "app/c3.h"

#define SIDE_HIST_MAX 10   /* the earlier questions and answers it's given, at most */

static void side_send(Thread *t)
{
    if (!t->session.agent.running && !agent_start(t)) {   /* (its session starts first, resumed, as Compact's does) */
        log_c3(t, "error", "The question on the side wasn't asked: Claude Code didn't start.");
        free(t->side_q); t->side_q = NULL;
        return;
    }
    if (!turn_side_question(&t->tn, t->side_q, t->side_hist)) {
        log_c3(t, "error", "The question on the side wasn't asked: Claude Code isn't running.");
        free(t->side_q); t->side_q = NULL;
        return;
    }
    t->side_waiting = TRUE;
    log_c3(t, "info", "Asked on the side: Claude Code is answering. It isn't added to the conversation.");
    invalidate_chrome();
}

void side_ask(Thread *t, const char *question)
{
    if (!t || !question) return;
    while (*question == ' ' || *question == '\n' || *question == '\t') question++;
    if (!*question) { log_c3(t, "info", "Type the question after /btw: Claude Code answers it on the side."); return; }
    if (t->provider != PROV_CLAUDE) {
        log_c3(t, "info", "A question on the side is Claude Code's (its /btw), so it wasn't sent. Send it as a message instead.");
        return;
    }
    if (t->side_waiting) {   /* one at a time: the next waits for this one's answer */
        if (t->side_next) { log_c3(t, "info", "A question on the side is already waiting: ask this one after it's answered."); return; }
        t->side_next = xstrdup(question);
        log_c3(t, "info", "This question on the side waits for the one before it to be answered.");
        return;
    }
    free(t->side_q);
    t->side_q = xstrdup(question);
    side_send(t);
}

static void side_show(void *c, int ok, const char *text)   /* its answer, or why there isn't one */
{
    Thread *t = c;
    if (!t->side_waiting) return;
    t->side_waiting = FALSE;
    cJSON *o = c3_event("side", text);
    cJSON_AddStringToObject(o, "question", t->side_q ? t->side_q : "");
    if (!ok) cJSON_AddTrueToObject(o, "failed");
    emit_c3(t, o);
    if (ok) {   /* kept for the next one, so a follow-up can build on it */
        cJSON *h = t->side_hist ? cJSON_Parse(t->side_hist) : NULL, *e = cJSON_CreateObject();
        if (!cJSON_IsArray(h)) { cJSON_Delete(h); h = cJSON_CreateArray(); }
        cJSON_AddStringToObject(e, "question", t->side_q ? t->side_q : "");
        cJSON_AddStringToObject(e, "response", text);
        cJSON_AddItemToArray(h, e);
        while (cJSON_GetArraySize(h) > SIDE_HIST_MAX) cJSON_DeleteItemFromArray(h, 0);
        free(t->side_hist);
        char *s = cJSON_PrintUnformatted(h);
        t->side_hist = s ? xstrdup(s) : NULL;
        cJSON_free(s);
        cJSON_Delete(h);
    }
    char say[600];   /* to a screen reader, whichever thread it is */
    snprintf(say, sizeof say, ok ? "Claude Code answered on the side: %.500s" : "The question on the side wasn't answered: %.500s", text);
    acc_announce_a(say);
    free(t->side_q);
    t->side_q = NULL;
    if (t->side_next) {   /* the one that waited */
        t->side_q = t->side_next;
        t->side_next = NULL;
        side_send(t);
    }
    invalidate_chrome();
}

static void side_ended(void *c)   /* its session ended: one being answered isn't; the next session starts with none before it */
{
    Thread *t = c;
    if (t->side_waiting) {
        t->side_waiting = FALSE;
        log_c3(t, "error", "The question on the side wasn't answered: Claude Code's session ended. Ask it again.");
    }
    free(t->side_q); t->side_q = NULL;
    free(t->side_next); t->side_next = NULL;
    free(t->side_hist); t->side_hist = NULL;
}

__attribute__((constructor)) static void side_register(void) { g_side_show = side_show; g_side_ended = side_ended; }

static BOOL when_side(Thread *t) { return t && t->provider == PROV_CLAUDE; }
static void run_side(Thread *t)   /* "/btw " in the message box, for the question */
{
    (void)t;
    composer_set("/btw ");
    SetFocus(g_input);
    int L = GetWindowTextLengthW(g_input);
    SendMessageW(g_input, EM_SETSEL, L, L);
}
CMD(k_cmd_side, 113, L"Ask Claude Code on the side\x2026", L"while it works: answered from the conversation, not added to it", NULL, NULL, NULL, when_side, run_side)
