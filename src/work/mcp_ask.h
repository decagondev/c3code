/* c3code work: when an MCP server asks you (roadmap 38), portable. An MCP server can ask, mid-tool-call, for a few
 * values (a form, from a JSON schema's top level: text, numbers, yes or no, a choice from a list; some required) or for
 * you to open a link. Claude Code passes the question to c3code (`elicitation`); this reads its form, checks what you
 * filled in, and makes the answer's content. The front ends draw the form and send accept, decline or cancel.
 * Claude's own questions (AskUserQuestion, roadmap 39) are made into the same form: each question a choice, of one or
 * several, that also takes your own words; their answer goes back as Claude Code takes it. */
#ifndef C3_MCP_ASK_H
#define C3_MCP_ASK_H
#include <stddef.h>

enum { MA_TEXT, MA_NUMBER, MA_INTEGER, MA_BOOL, MA_CHOICE, MA_UNSUPPORTED, MA_MULTI };   /* (MA_MULTI: several of the choices) */
#define MA_MAX_FIELDS 16
#define MA_MAX_OPTS 24

typedef struct {
    char name[64], title[128], desc[600];
    int type, required;
    char def[256];                       /* its default, as text ("" if none; "true"/"false" for yes or no) */
    int nopts;                           /* MA_CHOICE, MA_MULTI: the values, and how each is shown ("Summary \u2014 a brief overview") */
    char opt[MA_MAX_OPTS][96], opt_label[MA_MAX_OPTS][200];
    int other;                           /* a choice that also takes your own words in place of one */
    int has_min, has_max;                /* numbers: their range */
    double min, max;
    int min_len, max_len;                /* text: its length; MA_MULTI: how many may be chosen (-1: no limit) */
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
/* what's wrong with values[i] (one per field, as typed; "" for none; MA_MULTI: the chosen ones, one per line): the
 * field's index and why, or -1 */
int mcp_ask_check(const MaForm *f, const char *const *values, char *why, size_t cap);
/* the answer's content (a JSON object, a new string): each value as its type (MA_MULTI: an array), the empty ones left out */
char *mcp_ask_content(const MaForm *f, const char *const *values);
/* how a field asks, for a line of text: "Port (a whole number, 1 to 65535; required)" */
void mcp_ask_label(const MaField *x, char *out, size_t cap);

/* Claude's questions: AskUserQuestion's input (JSON: questions, each with question, header, options of label and
 * description, multiSelect) as a schema mcp_ask_parse reads, its fields q1..q4 in order (*order_out: a new JSON array);
 * NULL if it has no questions */
char *mcp_ask_claude_schema(const char *input_json, char **order_out);
/* how many questions, and the first one's text (for a line that says what it asks) */
int mcp_ask_claude_count(const char *input_json, char *first, size_t cap);
/* the answer Claude Code takes (allow's updatedInput, a new string): the questions as they came, and `answers`, each
 * question's text to the chosen label (several joined with ", "), or your own words */
char *mcp_ask_claude_answer(const char *input_json, const char *content_json);
/* Codex's own questions (item/tool/requestUserInput, roadmap 80) are read as Claude's are (mcp_ask_claude_schema on
 * {"questions": [...]}); their answer is {"<question id>": {"answers": ["<label or your words>", ...]}, ...} (a new
 * string; the unanswered left out, "{}" for none) */
char *mcp_ask_codex_answer(const char *input_json, const char *content_json);

#endif
