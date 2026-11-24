/* c3code work: team packs (roadmap 16a), portable. A pack is a git repository (or a folder) with pack.json
 * ({"name", "version", "description"}) and any of: AGENTS.md (the team's rules), recipes.md, plugins/<name>/plugin.json,
 * routing.json ({"<agent>": {"quick": model, "deep": model}}) and mcp.json ({"mcpServers": {...}}). This reads it, says
 * what it brings, merges what it brings into yours (yours wins where both say something), and fetches and updates it
 * with git. The front end asks, applies, and says what happened. */
#ifndef C3_PACK_CORE_H
#define C3_PACK_CORE_H
#include <stddef.h>
#include "cJSON.h"

typedef struct { char name[64], version[32], desc[300], error[200]; } PackManifest;
int pack_manifest_parse(const char *json, PackManifest *m);   /* 0: m->error says why */
int pack_version_newer(const char *a, const char *b);          /* a is newer than b (1.10.0 > 1.9.2) */
void pack_slug(const char *name, char *out, size_t cap);       /* "Acme Team" -> "acme-team", for its folder */

typedef struct { int rules, recipes, plugins, routing_agents, mcp_servers; } PackContents;
void pack_contents(const char *dir, PackContents *c);
/* "Acme team 1.4.0 brings: the team's rules (AGENTS.md), 6 recipes, 2 plugins, model routing for 2 agents, 3 MCP servers." */
void pack_summary(const PackManifest *m, const PackContents *c, char *out, size_t cap);
char *pack_file(const char *dir, const char *name);            /* a file of the pack (a new string), NULL if it hasn't one */

/* a pack's part of a Markdown file (AGENTS.md, recipes.md), between its markers: added, replaced (body), or taken out
 * (body NULL). The rest stays as it was. A new string. */
char *pack_section_merge(const char *text, const char *pack, const char *version, const char *body);
int pack_section_has(const char *text, const char *pack);

/* MCP servers: the project's .mcp.json and the packs' mcp.json, as one (the project's win on a name); NULL: none */
char *pack_mcp_merge(const char *project_json, const char *const *pack_jsons, int n);
/* routing: each agent the pack sets and you haven't, from it; how many it set */
int pack_routing_merge(cJSON *mine, const cJSON *pack);

/* fetching and updating, with git (git/git_core): a clone of source into dest; 0 on failure (err) */
int pack_fetch(const char *source, const char *dest, char *err, size_t cap);
/* a newer version upstream? 1 and its version, 0 not, -1 couldn't tell (err); pack_update takes it */
int pack_update_check(const char *dir, const char *have, char *newver, size_t cap, char *err, size_t errcap);
int pack_update(const char *dir);

/* a pack's rules in a project (its top folder): its part of AGENTS.md, and CLAUDE.md importing AGENTS.md so Claude
 * reads them too; body NULL takes them out. 1 if written. */
int pack_rules_apply(const char *top, const char *pack, const char *version, const char *body);
int pack_remove_dir(const char *dir);   /* a pack's folder, and all in it */

#endif
