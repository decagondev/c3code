/* c3code work: when an MCP server asks you (roadmap 38), portable. An MCP server can ask, mid-tool-call, for a few
 * values (a form, from a JSON schema's top level: text, numbers, yes or no, a choice from a list; some required) or for
 * you to open a link. Claude Code passes the question to c3code (`elicitation`); this reads its form, checks what you
 * filled in, and makes the answer's content. The front ends draw the form and send accept, decline or cancel. */
#ifndef C3_MCP_ASK_H
#define C3_MCP_ASK_H
#include <stddef.h>

enum { MA_TEXT, MA_NUMBER, MA_INTEGER, MA_BOOL, MA_CHOICE, MA_UNSUPPORTED };
#define MA_MAX_FIELDS 16
#define MA_MAX_OPTS 24

typedef struct {
    char name[64], title[128], desc[300];
    int type, required;
    char def[256];                       /* its default, as text ("" if none; "true"/"false" for yes or no) */
    int nopts;                           /* MA_CHOICE: the values, and how each is shown */
    char opt[MA_MAX_OPTS][96], opt_label[MA_MAX_OPTS][128];
    int has_min, has_max;                /* numbers: their range */
    double min, max;
    int min_len, max_len;                /* text: its length (-1: no limit) */
    char format[24];                     /* text: "email", "uri", "date", "date-time" (said, not checked) */
} MaField;

typedef struct {
    int n;
    MaField f[MA_MAX_FIELDS];
    int dropped;                         /* fields past MA_MAX_FIELDS, not shown */
    int can_accept;                      /* 0: a required field c3code can't draw (only decline or cancel) */
} MaForm;

/* the form from requested_schema (JSON), its fields in order_json's order if given (a JSON array of names) */
int mcp_ask_parse(const char *schema_json, const char *order_json, MaForm *f);
/* what's wrong with values[i] (one per field, as typed; "" for none): the field's index and why, or -1 */
int mcp_ask_check(const MaForm *f, const char *const *values, char *why, size_t cap);
/* the answer's content (a JSON object, a new string): each value as its type, the empty ones left out */
char *mcp_ask_content(const MaForm *f, const char *const *values);
/* how a field asks, for a line of text: "Port (a whole number, 1 to 65535; required)" */
void mcp_ask_label(const MaField *x, char *out, size_t cap);

#endif
