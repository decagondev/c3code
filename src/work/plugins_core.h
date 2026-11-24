/* c3code work: plugins (roadmap 3j), portable: the plugins folder read (a folder each, with a plugin.json:
 * work/plugin_manifest), whether a plugin is trusted (its manifest's SHA-256: a changed plugin asks again), a command's
 * environment (C3_* variables), running it, and where its output goes, in the desktop's words. The front end asks
 * the trust question and shows the result. */
#ifndef C3_PLUGINS_CORE_H
#define C3_PLUGINS_CORE_H
#include <stddef.h>
#include "work/plugin_manifest.h"

#define PLUGINS_MAX 32
typedef struct { char dir[1024], hash[65]; PluginDef def; int ok; } PluginInfo;   /* ok: usable; else def.error says why */

/* every <folder>/<name>/plugin.json, by name (the folder is made if it isn't there): *out gets them (free it); how many */
int plugins_scan(const char *folder, PluginInfo **out);
int plugin_trusted(const char *trust, const char *hash);         /* trust: the trusted manifests' hashes, a line each */
char *plugin_trust_add(const char *trust, const char *hash);     /* the list with it (a new string) */
/* "Run the plugin "x"? It runs this on <where>:\n\n<run>\n\nin <dir>\n\nOnly run plugins you trust. ..." */
void plugin_question(const PluginInfo *p, int k, const char *where, char *out, size_t cap);

typedef struct { const char *data_dir, *folder, *title, *agent, *project, *message; } PluginCtx;   /* NULL: not set */
char *plugin_run(const PluginInfo *p, int k, const PluginCtx *c, int *code, int *ran);   /* blocks (the background); its output */

enum { PR_ERROR, PR_SEND, PR_COMPOSER, PR_NOTIFY, PR_INFO };   /* where the output goes */
/* the output (out may be NULL), where it goes, and what's said: *text gets a new string */
int plugin_result(const char *title, int output, int ran, int code, const char *out, int has_thread, char **text);

#endif
