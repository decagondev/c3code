/* c3code: core/thread_log.c. A thread's event log: recording events (and announcing them on the event bus), and
 * reading the log back (its lines, which ones are your messages, the reply since the last one). */
#include "app/c3.h"

void log_c3(Thread *t, const char *kind, const char *text)   /* store a c3 event, then say so (core/events.h) */
{
    cJSON *o = cJSON_CreateObject();
    cJSON_AddStringToObject(o, "c3", kind);
    cJSON_AddStringToObject(o, "text", text);
    char *line = cJSON_PrintUnformatted(o);
    if (line) { thread_log_append(t, line); cJSON_free(line); }
    ev_publish(EV_RECORDED, t->id, NULL, o);
    cJSON_Delete(o);
}

void emit_c3(Thread *t, cJSON *o)
{
    char *line = cJSON_PrintUnformatted(o);   /* store it, then say so: listeners (the transcript) show it */
    if (line) { thread_log_append(t, line); cJSON_free(line); }
    ev_publish(EV_RECORDED, t->id, NULL, o);
    cJSON_Delete(o);
}

cJSON *c3_event(const char *kind, const char *text)
{
    cJSON *o = cJSON_CreateObject();
    cJSON_AddStringToObject(o, "c3", kind);
    cJSON_AddStringToObject(o, "text", text ? text : "");
    return o;
}

char **log_lines(Thread *t, int *n, char **storage)
{
    wchar_t path[MAX_PATH];
    thread_log_path(t, path);
    char *all = read_file(path, NULL);
    *storage = all;
    *n = 0;
    if (!all) return NULL;
    int cap = 64;
    char **v = malloc(cap * sizeof *v);
    for (char *p = all; *p; ) {
        char *nl = strchr(p, '\n');
        if (nl) *nl = 0;
        if (*p) {
            if (*n == cap) { cap *= 2; v = realloc(v, cap * sizeof *v); }
            v[(*n)++] = p;
        }
        if (!nl) break;
        p = nl + 1;
    }
    return v;
}

BOOL line_is_user(const char *l) { return strstr(l, "\"c3\":\"user\"") != NULL; }

char *reply_text(char **v, int from, int to)
{
    char *b = NULL;
    size_t l = 0, c = 0;
    for (int i = from; i < to; i++) {
        cJSON *j = cJSON_Parse(v[i]);
        if (!j) continue;
        const char *c3 = jstr(j, "c3"), *type = jstr(j, "type");
        if (c3 && !strcmp(c3, "text") && jstr(j, "text")) {
            if (l) buf_add(&b, &l, &c, "\n\n", 2);
            buf_add(&b, &l, &c, jstr(j, "text"), strlen(jstr(j, "text")));
        } else if (type && !strcmp(type, "assistant")) {
            const cJSON *block;
            cJSON_ArrayForEach(block, jpath(j, "message.content")) {
                const char *bt = jstr(block, "type"), *tx = jstr(block, "text");
                if (bt && !strcmp(bt, "text") && tx && *tx) {
                    if (l) buf_add(&b, &l, &c, "\n\n", 2);
                    buf_add(&b, &l, &c, tx, strlen(tx));
                }
            }
        }
        cJSON_Delete(j);
    }
    return b;
}
