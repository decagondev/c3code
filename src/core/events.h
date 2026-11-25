/* c3code core: the event bus. The core says what happened; listeners (the Win32 UI today) decide what to show.
 * Portable C, no platform headers. Publish and listen on the main thread (background work posts there first). */
#ifndef C3_EVENTS_H
#define C3_EVENTS_H

typedef enum {
    EV_RECORDED,    /* an event was stored in a thread's log; data: the event (a cJSON object, valid during the call) */
    EV_CHANGED,     /* a thread's state changed (busy, idle, usage, session...) */
    EV_APPROVAL,    /* an approval or question was asked or answered */
    EV_ATTENTION,   /* a thread needs you; text: what ("needs approval"), data: details (a UTF-8 string, may be NULL) */
    EV_TURN_DONE,   /* a turn finished */
    EV_STREAM,      /* the reply being written: text "begin", "append" (data: the new text), "commit" or "discard" */
    EV_CLOSING,     /* a thread is about to be deleted: let go of anything that shows it */
    EV_SENT,        /* you sent a message; text: what you typed, data: nonzero if it was the thread's first */
    EV_PUSHED,      /* a thread's branch was pushed (git/commit.c) */
    EV_DONE_FAILED, /* the definition of done still fails and its fix rounds are used up; text: the report for the agent */
    EV_TASK,        /* an agent's background task started, went on or ended (roadmap 44a); data: its message (a cJSON object, valid during the call) */
    EV_COUNT
} EvKind;

typedef struct { EvKind kind; int thread; const char *text; const void *data; } Event;
typedef void (*ev_listener)(const Event *e, void *ctx);

int ev_subscribe(EvKind kind, ev_listener fn, void *ctx);   /* an id for ev_unsubscribe, or -1 when full */
void ev_unsubscribe(int id);
void ev_publish(EvKind kind, int thread, const char *text, const void *data);   /* to every listener, in order */

#endif
