/* c3code providers: Claude Code's stream-json protocol as plain events. Portable C (uses cJSON), no platform headers.
 * Shared by the headless server now, and by the Windows app's Claude provider later. */
#ifndef C3_CLAUDE_STREAM_H
#define C3_CLAUDE_STREAM_H

typedef struct cJSON cJSON;

typedef enum { CS_INIT, CS_TEXT, CS_TOOL, CS_TOOL_RESULT, CS_RESULT, CS_CONTROL } CsKind;

typedef struct {
    CsKind kind;
    char *text;                   /* text, a tool's short summary, a tool result (cut short), the result's text (new strings) */
    char session[128];            /* CS_INIT: the session id (resume uses it) */
    char tool[64];                /* CS_TOOL: the tool's name */
    char id[96];                  /* CS_TOOL: its id; CS_TOOL_RESULT: the tool it answers (to pair them: traces) */
    char model[96];               /* CS_INIT: the model it runs */
    long long in_tokens, out_tokens, cache_read_tokens;   /* CS_RESULT: what the turn used, if it said */
    double cost, duration_ms;     /* CS_RESULT */
    int is_error;                 /* CS_RESULT / CS_TOOL_RESULT */
    int max_turns;                /* CS_RESULT: it stopped at the turn limit (offer to continue, not retry) */
} CsEvent;

/* One line from claude's stdout: the events in it (an assistant message may hold several blocks). Partial-message deltas
 * (stream_event) give none: callers that want live text read them on their own. Returns how many, up to max. */
int cs_parse(const char *line, CsEvent *ev, int max);
void cs_free(CsEvent *ev, int n);

/* A result message already parsed: fills e as CS_RESULT. Any "success..." subtype is a success. */
void cs_result_from(const cJSON *j, CsEvent *e);

/* Lines for claude's stdin (new strings): a user message, and an interrupt request. */
char *cs_user_message(const char *text, const char *session);
typedef struct { const char *media, *data; } CsImage;   /* "image/png", base64 */
char *cs_user_message_images(const char *text, const char *session, const CsImage *im, int n);   /* images first, then the text */
char *cs_interrupt(const char *request_id);

/* The command-line arguments after the program name, for a permission mode and an optional session to resume. */
void cs_args(char *dst, unsigned cap, const char *mode, const char *resume_session);

#endif
