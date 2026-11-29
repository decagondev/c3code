/* c3code work: Codex takes on Claude Code's setup (roadmap 69): what Codex finds (externalAgentConfig/detect's
 * items, each of a kind, with what it is, where, and its details), the items chosen as import's params, and how the
 * import went (externalAgentConfig/import/progress and /completed), in words. Portable C. */
#ifndef C3_EXT_IMPORT_H
#define C3_EXT_IMPORT_H
#include <stddef.h>

#define EI_MAX 40

typedef struct {
    char kind[24];          /* "SKILLS", "MCP_SERVER_CONFIG"... */
    char label[600];        /* "Skills (3: lint, deploy, docs) · this project" */
    int chosen;             /* all but past conversations (SESSIONS), unless you choose them */
} EiItem;

/* detect's params: this project's folder (if any) and your home */
char *ei_detect_params(const char *folder);
/* detect's result: its items, in its order. The count. */
int ei_parse(const char *result_json, EiItem *out, int max);
/* import's params: the chosen items, as detect said them (by their place in its list). NULL if none is chosen. */
char *ei_import_params(const char *result_json, const EiItem *items, int n);
/* A kind, in words: "Skills", "MCP servers", "CLAUDE.md, as AGENTS.md"... */
const char *ei_kind_words(const char *kind);
/* progress or completed's params, in words: what was brought over, kind by kind, and what wasn't, with why */
void ei_result_words(const char *params_json, int done, char *out, size_t cap);

#endif
