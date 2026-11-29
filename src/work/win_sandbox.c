/* c3code work: Codex's sandbox on Windows (roadmap 64). See win_sandbox.h. */
#include "work/win_sandbox.h"
#include "cJSON.h"
#include <stdio.h>
#include <string.h>

int ws_status(const char *s)
{
    if (!s) return WS_UNKNOWN;
    if (!strcmp(s, "ready")) return WS_READY;
    if (!strcmp(s, "notConfigured")) return WS_NOT_SET_UP;
    if (!strcmp(s, "updateRequired")) return WS_UPDATE;
    return WS_UNKNOWN;
}

#define WHAT "It's what keeps the commands Codex runs to the folders and network its mode allows. "
#define HOW "To set it up: Ctrl+K, \"Set up Codex's sandbox\" (as an administrator, which Windows asks for, is the stronger one)."

void ws_thread_words(int ws, char *out, size_t cap)
{
    if (!cap) return;
    if (ws == WS_NOT_SET_UP) snprintf(out, cap, "Codex says its sandbox isn't set up on this computer. " WHAT HOW);
    else if (ws == WS_UPDATE) snprintf(out, cap, "Codex says its sandbox needs setting up again (after an update). " WHAT HOW);
    else out[0] = 0;
}

void ws_doctor_words(int ws, const char *why, char *out, size_t cap)
{
    if (!cap) return;
    switch (ws) {
    case WS_READY: snprintf(out, cap, "set up"); break;
    case WS_NOT_SET_UP: snprintf(out, cap, "**not set up**: Ctrl+K, \"Set up Codex's sandbox\""); break;
    case WS_UPDATE: snprintf(out, cap, "**needs setting up again** (after an update): Ctrl+K, \"Set up Codex's sandbox\""); break;
    default:
        if (why && *why) snprintf(out, cap, "it couldn't say (%.300s)", why);
        else snprintf(out, cap, "it couldn't say");
    }
}

void ws_setup_words(int ws, int elevated, const char *why, char *out, size_t cap)
{
    if (!cap) return;
    if (ws == WS_SETUP_STARTED)
        snprintf(out, cap, elevated ? "Setting up Codex's sandbox as an administrator: Windows asks you first."
                                    : "Setting up Codex's sandbox as you (the weaker one, for when an administrator's is blocked).");
    else if (ws == WS_SETUP_DONE) snprintf(out, cap, "Codex's sandbox is set up.");
    else if (why && *why) snprintf(out, cap, "Codex couldn't set up its sandbox: %.400s", why);
    else snprintf(out, cap, "Codex couldn't set up its sandbox.");
}

char *ws_setup_params(int elevated, const char *folder)
{
    cJSON *p = cJSON_CreateObject();
    cJSON_AddStringToObject(p, "mode", elevated ? "elevated" : "unelevated");
    if (folder && *folder) cJSON_AddStringToObject(p, "cwd", folder);
    char *s = cJSON_PrintUnformatted(p);
    cJSON_Delete(p);
    return s;
}
