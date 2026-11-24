/* c3code: core/traces.c. Traces (roadmap 21) on the desktop: each agent's turn engine (providers/claude_engine.c and the rest) is told
 * to trace (engine/turn, work/trace), and each turn's span goes, as a line of OTLP/JSON, to the data folder's
 * traces\YYYY-MM-DD.jsonl, as c3code-server writes them. Whether, and whether with content: g_trace_on (on) and
 * g_trace_content (off: prompts, outputs and tool arguments can hold code and secrets), set in features/traces.c. */
#include "app/c3.h"

static const char *const k_tr_slug[PROV_COUNT] = { "claude", "codex", "grok", "opencode", "cursor", "gemini", "qwen", "goose", "copilot" };

void trace_sink_line(void *ctx, const char *json)
{
    (void)ctx;
    char rel[64];
    trace_day_file(pl_wall_ms(), rel, sizeof rel);
    wchar_t dir[MAX_PATH], path[MAX_PATH], wrel[64];
    _snwprintf(dir, MAX_PATH - 1, L"%ls\\traces", g_data_dir);
    dir[MAX_PATH - 1] = 0;
    CreateDirectoryW(dir, NULL);
    utf8_to_wbuf(rel + 7, wrel, 64);   /* (after "traces/") */
    _snwprintf(path, MAX_PATH - 1, L"%ls\\%ls", dir, wrel);
    path[MAX_PATH - 1] = 0;
    FILE *f = _wfopen(path, L"ab");
    if (!f) return;
    fputs(json, f);
    fputc('\n', f);
    fclose(f);
}

void thread_trace_on(Thread *t)   /* after turn_init, and when the setting changes: from its next turn */
{
    static char host[64];
    if (!host[0]) { DWORD n = sizeof host - 1; if (!GetComputerNameA(host, &n)) snprintf(host, sizeof host, "%s", "localhost"); }
    char uid[48];
    snprintf(uid, sizeof uid, "%s", t->uid);
    turn_trace_on(&t->tn, g_trace_on, g_trace_content, t->provider >= 0 && t->provider < PROV_COUNT ? k_tr_slug[t->provider] : "agent", uid, t->folder, C3_VERSION, host);
}
