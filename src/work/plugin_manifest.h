/* c3code work: a plugin's manifest (plugin.json): its commands and menu items, checked. Portable C (cJSON). */
#ifndef C3_PLUGIN_MANIFEST_H
#define C3_PLUGIN_MANIFEST_H

#define PLUGIN_MAX_ENTRIES 24
enum { PO_INFO, PO_SEND, PO_COMPOSER, PO_NOTIFY };   /* what happens to the command's output */
enum { PW_ALWAYS, PW_THREAD, PW_GIT };               /* when it's offered */
enum { PM_PALETTE, PM_PROJECT, PM_TRANSCRIPT, PM_SETTINGS };

typedef struct { char title[120], sub[200], run[600]; int output, when, menu; } PluginEntry;
typedef struct { char name[80], version[24]; PluginEntry e[PLUGIN_MAX_ENTRIES]; int n; char error[200]; } PluginDef;

/* {"name", "version", "commands": [{"title","subtitle","run","output","when"}], "menu": [{"menu","title","run",...}]}.
 * 1 if it's usable; else 0 and out->error says why. */
int plugin_parse(const char *json, PluginDef *out);

#endif
