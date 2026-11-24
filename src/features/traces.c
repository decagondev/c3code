/* c3code: features/traces.c. Traces (roadmap 21): each turn recorded as an OpenTelemetry span (the agent, the model,
 * tokens, cost, how it ended) with a child for each tool step, in the data folder's traces (core/traces.c writes them;
 * work/trace builds them). On unless you turn it off; prompts, outputs and tool arguments left out unless you turn them
 * on. The same files and shape as c3code-server's. */
#include "app/c3.h"

static void tr_flash(const wchar_t *w) { _snwprintf(g_flash, 119, L"%ls", w); g_flash[119] = 0; g_flash_tick = GetTickCount(); InvalidateRect(g_hwnd, &g_rc_status, FALSE); }

static void tr_apply(void)   /* agents running now: from their next turn */
{
    for (int i = 0; i < g_nthreads; i++) if (g_threads[i] && (g_threads[i]->tn.trace || g_trace_on)) thread_trace_on(g_threads[i]);
    save_index();
}

static const wchar_t *cmd_tr_rec_label(Thread *t) { (void)t; return g_trace_on ? L"Traces: stop recording turns" : L"Traces: record each turn"; }
static void cmd_tr_rec_run(Thread *t)
{
    (void)t;
    g_trace_on = !g_trace_on;
    tr_apply();
    tr_flash(g_trace_on ? L"Each turn is recorded as a trace (in the data folder's traces)." : L"Turns aren't recorded as traces now.");
}
CMD(k_cmd_tr_rec, 87, NULL, L"each turn as an OpenTelemetry span: the agent, model, tokens, cost, each tool step and how long it took", NULL, cmd_tr_rec_label, NULL, NULL, cmd_tr_rec_run)

static const wchar_t *cmd_tr_content_label(Thread *t) { (void)t; return g_trace_content ? L"Traces: leave out prompts and outputs" : L"Traces: include prompts and outputs"; }
static void cmd_tr_content_run(Thread *t)
{
    (void)t;
    g_trace_content = !g_trace_content;
    tr_apply();
    tr_flash(g_trace_content ? L"Traces now include prompts, replies and tool arguments: they can hold code and secrets." : L"Traces leave out prompts, replies and tool arguments.");
}
CMD(k_cmd_tr_content, 88, NULL, L"off unless you turn it on: they can hold code and secrets", NULL, cmd_tr_content_label, NULL, NULL, cmd_tr_content_run)

static void cmd_tr_folder_run(Thread *t)
{
    (void)t;
    wchar_t dir[MAX_PATH];
    _snwprintf(dir, MAX_PATH - 1, L"%ls\\traces", g_data_dir);
    dir[MAX_PATH - 1] = 0;
    CreateDirectoryW(dir, NULL);
    if (!getenv("C3CODE_NO_OPEN")) ShellExecuteW(g_hwnd, L"open", dir, NULL, NULL, SW_SHOWNORMAL);
}
CMD(k_cmd_tr_folder, 89, L"Traces: open the folder", L"a file a day, a line a turn, in OTLP/JSON", NULL, NULL, NULL, NULL, cmd_tr_folder_run)

static void tr_save(cJSON *st) { cJSON_AddBoolToObject(st, "trace_turns", g_trace_on); cJSON_AddBoolToObject(st, "trace_content", g_trace_content); }
static void tr_load(const cJSON *st)
{
    const cJSON *r = cJSON_GetObjectItemCaseSensitive(st, "trace_turns"), *c = cJSON_GetObjectItemCaseSensitive(st, "trace_content");
    g_trace_on = cJSON_IsBool(r) ? cJSON_IsTrue(r) : 1;
    g_trace_content = cJSON_IsTrue(c);
}
SETTINGS_HOOK(k_sh_traces, tr_save, tr_load)
