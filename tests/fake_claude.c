/* Scripted stand-in for `claude -p --input-format stream-json ...`.
 * Streams one message per second for 6 s per turn. Honours stream-json interrupts
 * ({"type":"control_request","request":{"subtype":"interrupt"}}) unless
 * FAKE_IGNORE_INTERRUPT=1, which tests c3code's fallback. */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <time.h>
#ifdef _WIN32
#include <windows.h>
#else
#include "fake_posix.h"
#include <sys/stat.h>
#endif
#ifdef _WIN32   /* agent teams (FAKE_WRITE): in a worktree, not the planner in the project */
static int in_worktree(void) { char d[1024]; DWORD n = GetCurrentDirectoryA(sizeof d, d); return n && n < sizeof d && strstr(d, ".worktrees"); }
static unsigned long my_pid(void) { return (unsigned long)GetCurrentProcessId(); }
#else
#include <unistd.h>
static int in_worktree(void) { char d[1024]; return getcwd(d, sizeof d) && strstr(d, ".worktrees"); }
static unsigned long my_pid(void) { return (unsigned long)getpid(); }
#endif
static char *slurp(const char *path)   /* a file's text, or NULL */
{
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    char *b = calloc(1, 65536);
    if (b) fread(b, 1, 65535, f);
    fclose(f);
    return b;
}
static CRITICAL_SECTION out_lock;
static HANDLE have_msg;
static volatile LONG interrupted, pending_msgs;
static char g_steer[160];   /* a message while it works (roadmap 61) */
static char g_steer_uuid[64]; static int g_steer_in;   /* its uuid, and taken in already (roadmap 88) */
static void wr(const char *s);
static void lifecycle(const char *u, const char *state)   /* (roadmap 88) as 2.1.334 says of a message given a uuid */
{
    char b[300];
    snprintf(b, sizeof b, "{\"type\":\"command_lifecycle\",\"command_uuid\":\"%s\",\"state\":\"%s\",\"uuid\":\"fake-lc\",\"session_id\":\"sess-fake\"}", u, state);
    wr(b);
}
static char *g_last_full;   /* the last user message's line, whole (a triage batch, roadmap 141) */
static char g_last_text[256];   /* the last user message's text, roughly (roadmap 48: /usage) */
static char g_last_uuid[64];
static HANDLE have_answer;   /* FAKE_ASK: c3code's control_response came */
static char g_answer[4096];
static volatile LONG g_uuid_n;
static int g_refused;
static int g_fast_opt;   /* Fast (roadmap 89): its --settings opt in ("fastMode":true) */
static int g_ac_on = 1; static double g_ac_win;   /* where it compacts (roadmap 86): auto-compact on; its --settings window (0: as it is) */
static void wr(const char *s)   /* (its main conversation's entries carry a uuid, as Claude Code's do: roadmap 67) */
{
    EnterCriticalSection(&out_lock);
    if (!strncmp(s, "{\"type\":\"assistant\"", 19) && !strstr(s, "\"uuid\"") && !strstr(s, "\"parent_tool_use_id\":\"")) { printf("{\"uuid\":\"fake-a-%ld\",", InterlockedIncrement(&g_uuid_n)); fputs(s + 1, stdout); }
    else fputs(s, stdout);
    fputc('\n', stdout); fflush(stdout); LeaveCriticalSection(&out_lock);
}
static volatile LONG g_bg_stop;   /* stop_task came (roadmap 56) */
static DWORD WINAPI bg_task(LPVOID p) {   /* FAKE_BG (roadmap 44): the background task ends after the turn, FAKE_BG ms on */
    (void)p;
    for (int waited = 0; waited < atoi(getenv("FAKE_BG")) && !g_bg_stop; waited += 100) Sleep(100);   /* (stop_task stops it: roadmap 56) */
    int fail = getenv("FAKE_BG_FAIL") != NULL, stop = g_bg_stop != 0;
    char m[600];
    snprintf(m, sizeof m, "{\"type\":\"system\",\"subtype\":\"task_notification\",\"task_id\":\"bg1\",\"tool_use_id\":\"tu_bg\",\"status\":\"%s\",\"output_file\":\"/tmp/claude/tasks/bg1.output\",\"summary\":\"%s\",\"usage\":{\"total_tokens\":0,\"tool_uses\":1,\"duration_ms\":%s}}",
             stop ? "stopped" : fail ? "failed" : "completed", stop ? "Stopped" : fail ? "Exited with code 1: 3 tests failed" : "212 tests passed", getenv("FAKE_BG"));
    wr(m);
    wr("{\"type\":\"system\",\"subtype\":\"background_tasks_changed\",\"tasks\":[]}");
    return 0;
}
static volatile LONG g_fg_on, g_fg_bg;   /* a command in the foreground (roadmap 95): running; sent to the background */
static volatile LONG g_in_turn;   /* a turn in progress (roadmap 97: it can't move then) */
static int dir_exists(const char *d)
{
#ifdef _WIN32
    DWORD a = GetFileAttributesA(d); return a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY);
#else
    struct stat st; return !stat(d, &st) && S_ISDIR(st.st_mode);
#endif
}
static void canon_dir(const char *d, char *out, size_t cap)
{
#ifdef _WIN32
    if (!GetFullPathNameA(d, (DWORD)cap, out, NULL)) snprintf(out, cap, "%s", d);
    size_t n = strlen(out); while (n > 3 && (out[n - 1] == '\\' || out[n - 1] == '/')) out[--n] = 0;
#else
    char *r = realpath(d, NULL); snprintf(out, cap, "%s", r ? r : d); free(r);
#endif
}
static int same_dir(const char *a, const char *b) { char x[1024], y[1024]; canon_dir(a, x, sizeof x); canon_dir(b, y, sizeof y); return !strcmp(x, y); }
static void json_str(const char *line, const char *key, char *out, size_t cap)   /* "key":"value", unescaped (simply) */
{
    char k[64]; snprintf(k, sizeof k, "\"%s\":\"", key);
    const char *q = strstr(line, k); size_t o = 0;
    out[0] = 0;
    if (!q) return;
    for (q += strlen(k); *q && *q != '"' && o + 1 < cap; q++) { if (*q == '\\' && q[1]) q++; out[o++] = *q; }
    out[o] = 0;
}
static void json_esc(const char *in, char *out, size_t cap)
{
    size_t o = 0;
    for (; *in && o + 3 < cap; in++) { if (*in == '\\' || *in == '"') out[o++] = '\\'; out[o++] = *in; }
    out[o] = 0;
}
static DWORD WINAPI fg_task(LPVOID p) {   /* ...which then ends between turns, as a background task's does */
    (void)p;
    Sleep(4000);
    wr("{\"type\":\"system\",\"subtype\":\"task_notification\",\"task_id\":\"bgf\",\"tool_use_id\":\"tu_fg\",\"status\":\"completed\",\"output_file\":\"/tmp/claude/tasks/bgf.output\",\"summary\":\"Background command \\\"Run the slow tests\\\" completed (exit code 0)\",\"usage\":{\"total_tokens\":0,\"tool_uses\":1,\"duration_ms\":9000}}");
    wr("{\"type\":\"system\",\"subtype\":\"background_tasks_changed\",\"tasks\":[]}");
    return 0;
}
static char g_signin_wait[64];   /* the wait for a sign-in, until its code comes (roadmap 52b) */
static DWORD WINAPI reader(LPVOID p) {
    (void)p;
    char line[1 << 16];
    int ignore = getenv("FAKE_IGNORE_INTERRUPT") != NULL;
    while (fgets(line, sizeof line, stdin)) {
        if (getenv("FAKE_INPUT_LOG")) { FILE *il = fopen(getenv("FAKE_INPUT_LOG"), "ab"); if (il) { fputs(line, il); fclose(il); } }   /* what it was sent, as it came */
        if (strstr(line, "\"control_request\"") && strstr(line, "\"interrupt\"")) {
            if (ignore) continue;
            char id[64] = "?", *q = strstr(line, "\"request_id\":\"");
            if (q) { q += 14; int k = 0; while (*q && *q != '"' && k < 63) id[k++] = *q++; id[k] = 0; }
            char buf[200];
            snprintf(buf, sizeof buf, "{\"type\":\"control_response\",\"response\":{\"subtype\":\"success\",\"request_id\":\"%s\"}}", id);
            wr(buf);
            InterlockedExchange(&interrupted, 1);
        } else if (strstr(line, "\"control_request\"") && (strstr(line, "\"mcp_authenticate\"") || strstr(line, "\"mcp_reconnect\"") || strstr(line, "\"mcp_toggle\"") || strstr(line, "\"mcp_status\"") || strstr(line, "\"mcp_oauth_callback_url\""))) {   /* roadmap 54, as 2.1.332 answers */
            static int signin_asks = -1, db_restarted, gh_off;   /* github signs in two status asks after its page opened */
            char id[96] = "?", *q = strstr(line, "\"request_id\":\""), buf[900];
            if (q) { q += 14; int k = 0; while (*q && *q != '"' && k < 95) id[k++] = *q++; id[k] = 0; }
            if (strstr(line, "\"mcp_authenticate\"")) {
                signin_asks = 0;
                snprintf(buf, sizeof buf, "{\"type\":\"control_response\",\"response\":{\"subtype\":\"success\",\"request_id\":\"%s\",\"response\":{\"authUrl\":\"https://github.com/login/oauth/authorize?client_id=fake&state=S1&redirect_uri=http%%3A%%2F%%2Flocalhost%%3A54321%%2Fcallback\",\"requiresUserAction\":true,\"callbackExpected\":true,\"redirectScheme\":\"localhost\",\"state\":\"S1\",\"callbackPort\":54321}}}", id);
            } else if (strstr(line, "\"mcp_oauth_callback_url\"")) {   /* the address the browser ended on, pasted back (roadmap 54b) */
                int good = strstr(line, "code=GOOD") != NULL;
                if (good) signin_asks = 5;
                snprintf(buf, sizeof buf, good ? "{\"type\":\"control_response\",\"response\":{\"subtype\":\"success\",\"request_id\":\"%s\",\"response\":{}}}"
                                               : "{\"type\":\"control_response\",\"response\":{\"subtype\":\"error\",\"request_id\":\"%s\",\"error\":\"OAuth state mismatch\"}}", id);
            } else if (strstr(line, "\"mcp_reconnect\"")) {
                db_restarted = 1;
                if (getenv("FAKE_MCP_STILL_FAILS")) snprintf(buf, sizeof buf, "{\"type\":\"control_response\",\"response\":{\"subtype\":\"error\",\"request_id\":\"%s\",\"error\":\"Failed to reconnect to db: spawn psql-mcp ENOENT\"}}", id);
                else snprintf(buf, sizeof buf, "{\"type\":\"control_response\",\"response\":{\"subtype\":\"success\",\"request_id\":\"%s\",\"response\":{}}}", id);
            } else if (strstr(line, "\"mcp_toggle\"")) {
                gh_off = 1;
                snprintf(buf, sizeof buf, "{\"type\":\"control_response\",\"response\":{\"subtype\":\"success\",\"request_id\":\"%s\",\"response\":{}}}", id);
            } else {
                int gh = signin_asks >= 0 && (getenv("FAKE_MCP_NEEDS_CALLBACK") ? signin_asks >= 5 : ++signin_asks >= 2);   /* (remote: only once its address came back) */
                snprintf(buf, sizeof buf, "{\"type\":\"control_response\",\"response\":{\"subtype\":\"success\",\"request_id\":\"%s\",\"response\":{\"mcpServers\":[{\"name\":\"github\",\"status\":\"%s\"},{\"name\":\"db\",\"status\":\"%s\"},{\"name\":\"docs\",\"status\":\"connected\"}]}}}",
                         id, gh_off ? "disabled" : gh ? "connected" : "needs-auth", db_restarted && !getenv("FAKE_MCP_STILL_FAILS") ? "connected" : "failed");
            }
            { FILE *mf = fopen("fake_claude_mcp.txt", "a"); if (mf) { fprintf(mf, "%s", line); fclose(mf); } }
            wr(buf);
        } else if (strstr(line, "\"control_request\"") && (strstr(line, "\"set_model\"") || strstr(line, "\"apply_flag_settings\"") || strstr(line, "\"get_settings\""))) {   /* in place (roadmap 55), as 2.1.332 answers */
            static char effort[32] = "";
            char id[96] = "?", *q = strstr(line, "\"request_id\":\""), buf[600];
            if (q) { q += 14; int k = 0; while (*q && *q != '"' && k < 95) id[k++] = *q++; id[k] = 0; }
            if (strstr(line, "\"set_model\"")) {
                char model[96] = "", *m = strstr(line, "\"model\":\"");
                if (m) { m += 9; int k = 0; while (*m && *m != '"' && k < 95) model[k++] = *m++; model[k] = 0; }
                if (strstr(model, "nope")) snprintf(buf, sizeof buf, "{\"type\":\"control_response\",\"response\":{\"subtype\":\"error\",\"request_id\":\"%s\",\"error\":\"Model '%s' not found\",\"error_code\":\"not_found\"}}", id, model);
                else snprintf(buf, sizeof buf, "{\"type\":\"control_response\",\"response\":{\"subtype\":\"success\",\"request_id\":\"%s\",\"response\":{\"model\":\"%s\"}}}", id, model);
            } else if (strstr(line, "\"apply_flag_settings\"")) {
                if (strstr(line, "\"autoCompactEnabled\":false")) g_ac_on = 0;   /* auto-compact off or on, at once (roadmap 86), as 2.1.334 does */
                if (strstr(line, "\"autoCompactEnabled\":true")) g_ac_on = 1;
                { FILE *ff = fopen("fake_claude_flags.txt", "a"); if (ff) { fprintf(ff, "%s", line); fclose(ff); } }
                char *e = strstr(line, "\"effortLevel\":\"");
                if (e) { e += 15; int k = 0; while (*e && *e != '"' && k < 31) effort[k++] = *e++; effort[k] = 0; }
                if (!strcmp(effort, "ludicrous")) effort[0] = 0;   /* (taken without a word, and not applied: as 2.1.332 does) */
                snprintf(buf, sizeof buf, "{\"type\":\"control_response\",\"response\":{\"subtype\":\"success\",\"request_id\":\"%s\"}}", id);
            } else snprintf(buf, sizeof buf, "{\"type\":\"control_response\",\"response\":{\"subtype\":\"success\",\"request_id\":\"%s\",\"response\":{\"effective\":{},\"applied\":{\"model\":\"claude-opus-5-5\",\"effort\":%s%s%s}}}}", id, effort[0] ? "\"" : "", effort[0] ? effort : "null", effort[0] ? "\"" : "");
            wr(buf);
        } else if (strstr(line, "\"control_request\"") && strstr(line, "\"set_permission_mode\"")) {   /* the mode in place (roadmap 57): as 2.1.332 answers, then its status */
            char id[96] = "?", mode[40] = "", *q = strstr(line, "\"request_id\":\""), *m = strstr(line, "\"mode\":\""), buf[600];
            if (q) { q += 14; int k = 0; while (*q && *q != '"' && k < 95) id[k++] = *q++; id[k] = 0; }
            if (m) { m += 8; int k = 0; while (*m && *m != '"' && k < 39) mode[k++] = *m++; mode[k] = 0; }
            static const char *ok_modes[] = { "acceptEdits", "auto", "bypassPermissions", "default", "dontAsk", "plan" };
            int known = 0;
            for (int k = 0; k < 6; k++) if (!strcmp(mode, ok_modes[k])) known = 1;
            if (!known) snprintf(buf, sizeof buf, "{\"type\":\"control_response\",\"response\":{\"subtype\":\"error\",\"request_id\":\"%s\",\"error\":\"Cannot set permission mode: must be one of acceptEdits, auto, bypassPermissions, default, dontAsk, plan\",\"error_code\":\"invalid_mode\"}}", id);
            else snprintf(buf, sizeof buf, "{\"type\":\"control_response\",\"response\":{\"subtype\":\"success\",\"request_id\":\"%s\",\"response\":{\"mode\":\"%s\"}}}", id, mode);
            wr(buf);
            if (known) { snprintf(buf, sizeof buf, "{\"type\":\"system\",\"subtype\":\"status\",\"status\":null,\"permissionMode\":\"%s\",\"uuid\":\"u-pm\",\"session_id\":\"sess-fake\"}", mode); wr(buf); }
        } else if (strstr(line, "\"control_request\"") && strstr(line, "\"list_permission_rules\"")) {   /* what it may do here (roadmap 65): as the SDK's types say */
            char id[96] = "?", *q = strstr(line, "\"request_id\":\""), buf[6000];
            if (q) { q += 14; int k = 0; while (*q && *q != '"' && k < 95) id[k++] = *q++; id[k] = 0; }
            char cwd[1024] = "", cwdj[2100], local[2000] = "", *L = NULL;   /* (and the rules in its folder's local settings file, kept there: roadmap 83) */
#ifdef _WIN32
            GetCurrentDirectoryA(sizeof cwd, cwd);
            L = slurp(".claude\\settings.local.json");
#else
            if (!getcwd(cwd, sizeof cwd)) cwd[0] = 0;
            L = slurp(".claude/settings.local.json");
#endif
            { char *o = cwdj; for (char *c = cwd; *c && o < cwdj + sizeof cwdj - 3; c++) { if (*c == '\\' || *c == '"') *o++ = '\\'; *o++ = *c; } *o = 0; }
            static const char *const kinds[] = { "allow", "ask", "deny" };
            for (int k = 0; L && k < 3; k++) {
                char key[16];
                snprintf(key, sizeof key, "\"%s\"", kinds[k]);
                char *a = strstr(L, key), *e;
                if (!a || !(a = strchr(a, '[')) || !(e = strchr(a, ']'))) continue;
                for (char *q2 = a; (q2 = strchr(q2, '"')) && q2 < e; ) {
                    char *z = strchr(q2 + 1, '"');
                    if (!z || z > e) break;
                    size_t n0 = strlen(local);
                    snprintf(local + n0, sizeof local - n0, "{\"behavior\":\"%s\",\"source\":\"localSettings\",\"rule\":\"%.*s\",\"editability\":\"persistent\"},", kinds[k], (int)(z - q2 - 1), q2 + 1);
                    q2 = z + 1;
                }
            }
            snprintf(buf, sizeof buf, "{\"type\":\"control_response\",\"response\":{\"subtype\":\"success\",\"request_id\":\"%s\",\"response\":{\"state\":{\"rules\":[%s"
                "{\"behavior\":\"allow\",\"source\":\"projectSettings\",\"rule\":\"Bash(npm run test:*)\",\"description\":{\"prefix\":\"Any Bash command starting with \",\"emphasis\":\"npm run test\"},\"editability\":\"persistent\"},"
                "{\"behavior\":\"deny\",\"source\":\"userSettings\",\"rule\":\"Read(./.env)\",\"editability\":\"persistent\"}%s],"
                "\"workspaceDirectories\":[{\"path\":\"C:\\\\shared\",\"source\":\"localSettings\"}],\"originalCwd\":\"%s\",\"managedOnly\":false,"
                "\"errors\":[%s]}}}}", id, local, L ? ",{\"behavior\":\"allow\",\"source\":\"session\",\"rule\":\"WebSearch\",\"editability\":\"session\"}" : "", cwdj, L ? "" : "{\"file\":\"C:\\\\proj\\\\.claude\\\\settings.local.json\",\"path\":\"\",\"message\":\"Invalid JSON\"}");
            free(L);
            wr(buf);
        } else if (strstr(line, "\"control_request\"") && strstr(line, "\"cancel_async_message\"")) {   /* a message sent while it works, taken back while it waits (roadmap 88), as 2.1.334 answers; FAKE_UNSTEER_LATE: it had just taken it in */
            char id[96] = "?", u[64] = "", *q = strstr(line, "\"request_id\":\""), buf[400];
            if (q) { q += 14; int k = 0; while (*q && *q != '"' && k < 95) id[k++] = *q++; id[k] = 0; }
            if ((q = strstr(line, "\"message_uuid\":\""))) { q += 16; int k = 0; while (*q && *q != '"' && k < 63) u[k++] = *q++; u[k] = 0; }
            int waits = g_steer[0] && !g_steer_in && !strcmp(u, g_steer_uuid);
            if (waits && getenv("FAKE_UNSTEER_LATE")) { lifecycle(u, "started"); g_steer_in = 1; waits = 0; }
            if (waits) { g_steer[0] = 0; lifecycle(u, "cancelled"); snprintf(buf, sizeof buf, "{\"type\":\"control_response\",\"response\":{\"subtype\":\"success\",\"request_id\":\"%s\",\"response\":{\"cancelled\":true,\"message_uuid\":\"%s\"}}}", id, u); }
            else snprintf(buf, sizeof buf, "{\"type\":\"control_response\",\"response\":{\"subtype\":\"success\",\"request_id\":\"%s\",\"response\":{\"cancelled\":false}}}", id);
            wr(buf);
        } else if (strstr(line, "\"control_request\"") && strstr(line, "\"side_question\"")) {   /* a question on the side (roadmap 87), as 2.1.334 answers: started, then its answer; FAKE_SIDE_MS: how long it takes; FAKE_SIDE_FAIL: an error */
            char id[96] = "?", *q = strstr(line, "\"request_id\":\""), buf[1400], qs[300] = "";
            if (q) { q += 14; int k = 0; while (*q && *q != '"' && k < 95) id[k++] = *q++; id[k] = 0; }
            if ((q = strstr(line, "\"question\":\""))) { q += 12; int k = 0; while (*q && *q != '"' && k < 299) { if (*q == '\\' && q[1]) q++; qs[k++] = *q++; } qs[k] = 0; }
            int nh = 0;
            for (char *r = strstr(line, "\"history\""); r && (r = strstr(r, "\"response\":")); r++) nh++;
            snprintf(buf, sizeof buf, "{\"type\":\"system\",\"subtype\":\"control_request_progress\",\"request_id\":\"%s\",\"status\":\"started\",\"uuid\":\"fake-p\",\"session_id\":\"fake\"}", id);
            wr(buf);
            if (getenv("FAKE_SIDE_MS")) Sleep(atoi(getenv("FAKE_SIDE_MS")));
            if (getenv("FAKE_SIDE_FAIL")) snprintf(buf, sizeof buf, "{\"type\":\"control_response\",\"response\":{\"subtype\":\"error\",\"request_id\":\"%s\",\"error\":\"%s\"}}", id, getenv("FAKE_SIDE_FAIL"));
            else snprintf(buf, sizeof buf, "{\"type\":\"control_response\",\"response\":{\"subtype\":\"success\",\"request_id\":\"%s\",\"response\":{\"response\":\"Side answer to: %s (%d before)\",\"synthetic\":false}}}", id, qs, nh);
            wr(buf);
        } else if (strstr(line, "\"control_request\"") && strstr(line, "\"get_hooks_listing\"")) {   /* which hooks run (roadmap 62): as the SDK's types say */
            char id[96] = "?", *q = strstr(line, "\"request_id\":\""), buf[2400];
            if (q) { q += 14; int k = 0; while (*q && *q != '"' && k < 95) id[k++] = *q++; id[k] = 0; }
            snprintf(buf, sizeof buf, "{\"type\":\"control_response\",\"response\":{\"subtype\":\"success\",\"request_id\":\"%s\",\"response\":{"
                "\"events\":[{\"name\":\"PreToolUse\",\"summary\":\"Before a tool runs\",\"supportsMatcher\":true,\"hookCount\":1},{\"name\":\"Stop\",\"summary\":\"When it stops\",\"supportsMatcher\":false,\"hookCount\":1}],"
                "\"hooks\":[{\"event\":\"PreToolUse\",\"matcher\":\"Bash\",\"source\":\"projectSettings\",\"sourceLabel\":\"Project settings\",\"type\":\"command\",\"displayText\":\"./scripts/check.sh\",\"commandText\":\"./scripts/check.sh\",\"contentLabel\":\"Command\",\"timeout\":30},"
                "{\"event\":\"Stop\",\"matcher\":\"\",\"source\":\"userSettings\",\"sourceLabel\":\"User settings\",\"type\":\"command\",\"displayText\":\"notify-send done\",\"commandText\":\"notify-send done\",\"contentLabel\":\"Command\",\"disabled\":true}],"
                "\"eventCatalog\":[]}}}", id);
            wr(buf);
        } else if (strstr(line, "\"control_request\"") && strstr(line, "\"get_usage\"")) {   /* how much of the plan is used (roadmap 58): as the SDK's types say; FAKE_PLAN=apikey: none */
            char id[96] = "?", *q = strstr(line, "\"request_id\":\""), buf[2000], r5[40], r7[40];
            if (q) { q += 14; int k = 0; while (*q && *q != '"' && k < 95) id[k++] = *q++; id[k] = 0; }
            time_t a = time(NULL) + 2 * 3600 + 10 * 60 + 20, b = time(NULL) + 3 * 86400 + 30;
            strftime(r5, sizeof r5, "%Y-%m-%dT%H:%M:%SZ", gmtime(&a));
            strftime(r7, sizeof r7, "%Y-%m-%dT%H:%M:%SZ", gmtime(&b));
            if (getenv("FAKE_PLAN") && !strcmp(getenv("FAKE_PLAN"), "apikey"))
                snprintf(buf, sizeof buf, "{\"type\":\"control_response\",\"response\":{\"subtype\":\"success\",\"request_id\":\"%s\",\"response\":{\"session\":{\"total_cost_usd\":0,\"total_api_duration_ms\":0,\"total_duration_ms\":812,\"total_lines_added\":0,\"total_lines_removed\":0,\"model_usage\":{}},\"subscription_type\":null,\"rate_limits_available\":false,\"rate_limits\":null,\"behaviors\":null}}}", id);
            else snprintf(buf, sizeof buf, "{\"type\":\"control_response\",\"response\":{\"subtype\":\"success\",\"request_id\":\"%s\",\"response\":{\"session\":{\"total_cost_usd\":0,\"total_api_duration_ms\":0,\"total_duration_ms\":812,\"total_lines_added\":0,\"total_lines_removed\":0,\"model_usage\":{}},\"subscription_type\":\"max\",\"rate_limits_available\":true,"
                "\"rate_limits\":{\"five_hour\":{\"utilization\":42,\"resets_at\":\"%s\"},\"seven_day\":{\"utilization\":18,\"resets_at\":\"%s\"},\"seven_day_opus\":null,\"model_scoped\":[{\"display_name\":\"Fable\",\"utilization\":30,\"resets_at\":\"%s\"}],\"extra_usage\":{\"is_enabled\":false,\"monthly_limit\":null,\"used_credits\":null,\"utilization\":null}},\"behaviors\":null}}}", id, r5, r7, r7);
            wr(buf);
        } else if (strstr(line, "\"control_request\"") && strstr(line, "\"get_context_usage\"")) {   /* its own account of its context (roadmap 59): as 2.1.332 answers the summary */
            char id[96] = "?", *q = strstr(line, "\"request_id\":\""), buf[2400];
            if (q) { q += 14; int k = 0; while (*q && *q != '"' && k < 95) id[k++] = *q++; id[k] = 0; }
            double fu = 32783, fw = 1000000, fc = 967000;   /* how full (roadmap 85): its folder's fake_context, "used window threshold" (-1: it won't compact) */
            { FILE *fx = fopen("fake_context", "r"); if (fx) { if (fscanf(fx, "%lf %lf %lf", &fu, &fw, &fc) != 3) fc = 0; fclose(fx); } else if (g_ac_win > 0) { fw = g_ac_win; fc = fw - 33000; } }   /* (its --settings window, roadmap 86) */
            if (!g_ac_on) fc = -1;
            char thr[64];
            if (fc > 0) snprintf(thr, sizeof thr, "\"autoCompactThreshold\":%.0f,", fc); else thr[0] = 0;
            if (getenv("FAKE_CONTEXT_FAIL")) snprintf(buf, sizeof buf, "{\"type\":\"control_response\",\"response\":{\"subtype\":\"error\",\"request_id\":\"%s\",\"error\":\"Context usage is unavailable before the first message\"}}", id);
            else snprintf(buf, sizeof buf, "{\"type\":\"control_response\",\"response\":{\"subtype\":\"success\",\"request_id\":\"%s\",\"response\":{\"categories\":["
                "{\"id\":\"system_prompt\",\"name\":\"System prompt\",\"tokens\":3961,\"color\":\"promptBorder\",\"kind\":\"used\"},"
                "{\"id\":\"system_tools\",\"name\":\"System tools\",\"tokens\":23290,\"color\":\"inactive\",\"kind\":\"used\"},"
                "{\"id\":\"memory_files\",\"name\":\"Memory files\",\"tokens\":412,\"color\":\"claude\",\"kind\":\"used\"},"
                "{\"id\":\"messages\",\"name\":\"Messages\",\"tokens\":5120,\"color\":\"purple\",\"kind\":\"used\"},"
                "{\"id\":\"mcp_tools_deferred\",\"name\":\"MCP tools (deferred)\",\"tokens\":9410,\"color\":\"inactive\",\"isDeferred\":true,\"kind\":\"deferred\"},"
                "{\"id\":\"autocompact_buffer\",\"name\":\"Autocompact buffer\",\"tokens\":33000,\"color\":\"inactive\",\"kind\":\"buffer\"},"
                "{\"id\":\"free_space\",\"name\":\"Free space\",\"tokens\":925217,\"color\":\"promptBorder\",\"kind\":\"free\"}],"
                "\"totalTokens\":%.0f,\"maxTokens\":%.0f,\"rawMaxTokens\":1000000,\"percentage\":3,\"gridRows\":[],\"model\":\"claude-opus-5-5\","
                "\"memoryFiles\":[{\"path\":\"C:\\\\proj\\\\CLAUDE.md\",\"type\":\"Project\",\"tokens\":412}],"
                "\"mcpTools\":[{\"name\":\"mcp__github__search\",\"serverName\":\"github\",\"tokens\":5200,\"isLoaded\":false},{\"name\":\"mcp__github__issue\",\"serverName\":\"github\",\"tokens\":4210,\"isLoaded\":false}],"
                "\"agents\":[],%s\"isAutoCompactEnabled\":%s}}}", id, fu, fw, thr, fc < 0 ? "false" : "true");
            wr(buf);
        } else if (strstr(line, "\"control_request\"") && strstr(line, "\"get_task_output\"")) {   /* a background task's output (roadmap 60): as 2.1.332 answers; it grows as the task runs */
            static int asked;
            char id[96] = "?", *q = strstr(line, "\"request_id\":\""), buf[1200];
            if (q) { q += 14; int k = 0; while (*q && *q != '"' && k < 95) id[k++] = *q++; id[k] = 0; }
            if (strstr(line, "\"task_id\":\"bg1\"")) {
                asked++;
                char out[700] = "> app@1.0.0 test\\n> jest\\n";
                for (int k = 0; k < asked && k < 6; k++) { char l[80]; snprintf(l, sizeof l, "PASS test/part%d.test.js\\n", k + 1); strcat(out, l); }
                snprintf(buf, sizeof buf, "{\"type\":\"control_response\",\"response\":{\"subtype\":\"success\",\"request_id\":\"%s\",\"response\":{\"output\":\"%s\",\"total_bytes\":%d,\"truncated\":false}}}", id, out, 30 + 25 * asked);
            } else snprintf(buf, sizeof buf, "{\"type\":\"control_response\",\"response\":{\"subtype\":\"error\",\"request_id\":\"%s\",\"error\":\"get_task_output: no shell or Monitor task with that task_id in this session\"}}", id);
            wr(buf);
        } else if (strstr(line, "\"control_request\"") && strstr(line, "\"background_tasks\"")) {   /* sent to the background (roadmap 95): as 2.1.336 answers, for the one it names */
            char id[96] = "?", *q = strstr(line, "\"request_id\":\""), buf[300];
            if (q) { q += 14; int k = 0; while (*q && *q != '"' && k < 95) id[k++] = *q++; id[k] = 0; }
            int go = g_fg_on && !g_fg_bg && strstr(line, "\"tool_use_id\":\"tu_fg\"");
            { FILE *bf = fopen("fake_claude_bg.txt", "a"); if (bf) { fputs(line, bf); fclose(bf); } }
            if (go) {
                InterlockedExchange(&g_fg_bg, 1);
                wr("{\"type\":\"system\",\"subtype\":\"background_tasks_changed\",\"tasks\":[{\"task_id\":\"bgf\",\"task_type\":\"local_bash\",\"description\":\"Run the slow tests\"}]}");
                wr("{\"type\":\"system\",\"subtype\":\"task_updated\",\"task_id\":\"bgf\",\"patch\":{\"is_backgrounded\":true}}");
            }
            snprintf(buf, sizeof buf, "{\"type\":\"control_response\",\"response\":{\"subtype\":\"success\",\"request_id\":\"%s\",\"response\":{\"backgrounded\":%s}}}", id, go ? "true" : "false");
            wr(buf);
        } else if (strstr(line, "\"control_request\"") && strstr(line, "\"set_cwd\"")) {   /* its own /cd (roadmap 97): as 2.1.336 answers; a folder whose name has "untrusted" in it needs trust */
            char id[96] = "?", *q = strstr(line, "\"request_id\":\""), buf[3000], path[1024], trusted[1024], c[1024], here[1024], ce[2100], msg[1200];
            if (q) { q += 14; int k = 0; while (*q && *q != '"' && k < 95) id[k++] = *q++; id[k] = 0; }
            { FILE *cf = fopen("fake_claude_cd.txt", "a"); if (cf) { fprintf(cf, "%s\n", line); fclose(cf); } }
            json_str(line, "path", path, sizeof path);
            json_str(line, "trusted_directory", trusted, sizeof trusted);
#ifdef _WIN32
            GetCurrentDirectoryA(sizeof here, here);
#else
            if (!getcwd(here, sizeof here)) here[0] = 0;
#endif
            canon_dir(path, c, sizeof c);
            json_esc(c, ce, sizeof ce);
            if (!*path) snprintf(buf, sizeof buf, "{\"type\":\"control_response\",\"response\":{\"subtype\":\"error\",\"request_id\":\"%s\",\"error\":\"set_cwd: invalid request \\u2014 path must be a non-empty string\"}}", id);
            else if (!dir_exists(path)) {
                snprintf(msg, sizeof msg, "Couldn't find a directory at %s.", path);
                json_esc(msg, ce, sizeof ce);
                snprintf(buf, sizeof buf, "{\"type\":\"control_response\",\"response\":{\"subtype\":\"success\",\"request_id\":\"%s\",\"response\":{\"status\":\"rejected\",\"reason\":\"not_found\",\"message\":\"%s\"}}}", id, ce);
            } else if (InterlockedCompareExchange(&g_in_turn, 0, 0))
                snprintf(buf, sizeof buf, "{\"type\":\"control_response\",\"response\":{\"subtype\":\"success\",\"request_id\":\"%s\",\"response\":{\"status\":\"rejected\",\"reason\":\"busy\",\"message\":\"A turn is in progress \\u2014 the working directory can only change while the session is idle. Wait for the turn to finish (or interrupt it), then retry.\"}}}", id);
            else if (strstr(c, "untrusted") && strcmp(trusted, c) && !same_dir(here, c))   /* (the session's own folder is trusted already) */
                snprintf(buf, sizeof buf, "{\"type\":\"control_response\",\"response\":{\"subtype\":\"success\",\"request_id\":\"%s\",\"response\":{\"status\":\"needs_trust\",\"directory\":\"%s\"}}}", id, ce);
            else {
                char h[1024]; canon_dir(here, h, sizeof h);
                int same = !strcmp(h, c);
#ifdef _WIN32
                SetCurrentDirectoryA(c);
#else
                if (chdir(c)) {}
#endif
                snprintf(buf, sizeof buf, "{\"type\":\"control_response\",\"response\":{\"subtype\":\"success\",\"request_id\":\"%s\",\"response\":{\"status\":\"ok\",\"cwd\":\"%s\",\"changed\":%s,\"transcript_relocated\":true}}}", id, ce, same ? "false" : "true");
            }
            wr(buf);
        } else if (strstr(line, "\"control_request\"") && strstr(line, "\"get_status\"")) {   /* its own /status (roadmap 96): as 2.1.336 answers; FAKE_STATUS_FAIL: an error */
            char id[96] = "?", *q = strstr(line, "\"request_id\":\""), buf[1200];
            if (q) { q += 14; int k = 0; while (*q && *q != '"' && k < 95) id[k++] = *q++; id[k] = 0; }
            if (getenv("FAKE_STATUS_FAIL")) snprintf(buf, sizeof buf, "{\"type\":\"control_response\",\"response\":{\"subtype\":\"error\",\"request_id\":\"%s\",\"error\":\"Status is unavailable right now\"}}", id);
            else snprintf(buf, sizeof buf, "{\"type\":\"control_response\",\"response\":{\"subtype\":\"success\",\"request_id\":\"%s\",\"response\":{\"sections\":["
                "{\"title\":\"Session\",\"rows\":[{\"label\":\"Version\",\"value\":\"2.1.336\"},{\"label\":\"Session ID\",\"value\":\"sess-status\"},{\"label\":\"Login method\",\"value\":\"Claude Max account\"},{\"label\":\"Proxy\",\"value\":\"http://proxy.example:3128\"}]},"
                "{\"title\":\"Environment\",\"rows\":[{\"label\":\"Model\",\"value\":\"claude-opus-5-5\"},{\"label\":\"MCP servers\",\"value\":\"1 connected \u00b7 /mcp\"},{\"value\":\"Settings come from the project and the user.\"}]}]}}}", id);
            wr(buf);
        } else if (strstr(line, "\"control_request\"") && strstr(line, "\"stop_task\"")) {   /* one background task (roadmap 56): as 2.1.332 answers, then its notification */
            char id[96] = "?", *q = strstr(line, "\"request_id\":\""), buf[300];
            if (q) { q += 14; int k = 0; while (*q && *q != '"' && k < 95) id[k++] = *q++; id[k] = 0; }
            snprintf(buf, sizeof buf, "{\"type\":\"control_response\",\"response\":{\"subtype\":\"success\",\"request_id\":\"%s\",\"response\":{}}}", id);
            wr(buf);
            if (strstr(line, "\"task_id\":\"bg1\"")) InterlockedExchange(&g_bg_stop, 1);
        } else if (strstr(line, "\"control_request\"") && strstr(line, "\"claude_oauth_callback\"")) {   /* the code pasted back (roadmap 52b): FAKE_SIGNIN_CODE is the right one */
            char id[64] = "?", *q = strstr(line, "\"request_id\":\""), buf[900];
            if (q) { q += 14; int k = 0; while (*q && *q != '"' && k < 63) id[k++] = *q++; id[k] = 0; }
            { FILE *sf = fopen("fake_claude_signin.txt", "a"); if (sf) { fprintf(sf, "%s\n", line); fclose(sf); } }
            int good = getenv("FAKE_SIGNIN_CODE") && strstr(line, getenv("FAKE_SIGNIN_CODE")) && strstr(line, "\"state\":\"ST1\"");
            snprintf(buf, sizeof buf, good ? "{\"type\":\"control_response\",\"response\":{\"subtype\":\"success\",\"request_id\":\"%s\",\"response\":{}}}"
                                           : "{\"type\":\"control_response\",\"response\":{\"subtype\":\"error\",\"request_id\":\"%s\",\"error\":\"Invalid authorization code\"}}", id);
            wr(buf);
            if (g_signin_wait[0]) {
                if (good) snprintf(buf, sizeof buf, "{\"type\":\"control_response\",\"response\":{\"subtype\":\"success\",\"request_id\":\"%s\",\"response\":{\"account\":{\"email\":\"me@example.com\",\"subscriptionType\":\"max\"}}}}", g_signin_wait);
                else snprintf(buf, sizeof buf, "{\"type\":\"control_response\",\"response\":{\"subtype\":\"error\",\"request_id\":\"%s\",\"error\":\"Invalid authorization code\"}}", g_signin_wait);
                wr(buf);
                g_signin_wait[0] = 0;
            }
        } else if (strstr(line, "\"control_request\"") && (strstr(line, "\"claude_authenticate\"") || strstr(line, "\"claude_oauth_wait_for_completion\""))) {   /* signing in (roadmap 52), as 2.1.332 answers */
            char id[64] = "?", *q = strstr(line, "\"request_id\":\""), buf[1200];
            if (q) { q += 14; int k = 0; while (*q && *q != '"' && k < 63) id[k++] = *q++; id[k] = 0; }
            { FILE *sf = fopen("fake_claude_signin.txt", "a"); if (sf) { fprintf(sf, "%s\n", strstr(line, "claude_authenticate") ? "authenticate" : "wait"); fclose(sf); } }
            if (strstr(line, "\"claude_authenticate\""))
                snprintf(buf, sizeof buf, "{\"type\":\"control_response\",\"response\":{\"subtype\":\"success\",\"request_id\":\"%s\",\"response\":{\"manualUrl\":\"https://claude.com/cai/oauth/authorize?code=true&fake=manual&state=ST1\",\"automaticUrl\":\"https://claude.com/cai/oauth/authorize?code=true&fake=automatic\"}}}", id);
            else if (getenv("FAKE_SIGNIN_CODE")) { snprintf(g_signin_wait, sizeof g_signin_wait, "%s", id); continue; }   /* (remote: it waits for the code) */
            else {
                Sleep(getenv("FAKE_SIGNIN_MS") ? atoi(getenv("FAKE_SIGNIN_MS")) : 1500);   /* you, in the browser */
                if (getenv("FAKE_SIGNIN_FAIL")) snprintf(buf, sizeof buf, "{\"type\":\"control_response\",\"response\":{\"subtype\":\"error\",\"request_id\":\"%s\",\"error\":\"%s\"}}", id, getenv("FAKE_SIGNIN_FAIL"));
                else snprintf(buf, sizeof buf, "{\"type\":\"control_response\",\"response\":{\"subtype\":\"success\",\"request_id\":\"%s\",\"response\":{\"account\":{\"email\":\"me@example.com\",\"subscriptionType\":\"max\"}}}}", id);
            }
            wr(buf);
        } else if (strstr(line, "\"control_request\"") && strstr(line, "\"rewind_files\"")) {   /* a rewind's files (roadmap 71): as the SDK's RewindFilesResult says; only with checkpointing on */
            char id[96] = "?", *q = strstr(line, "\"request_id\":\""), buf[1200];
            if (q) { q += 14; int k = 0; while (*q && *q != '"' && k < 95) id[k++] = *q++; id[k] = 0; }
            { FILE *rf = fopen("fake_claude_rewind.txt", "a"); if (rf) { fprintf(rf, "%s\n", line); fclose(rf); } }
            FILE *tf = fopen("touched.txt", "rb");
            int had = tf != NULL;
            if (tf) fclose(tf);
            if (!getenv("CLAUDE_CODE_ENABLE_SDK_FILE_CHECKPOINTING"))
                snprintf(buf, sizeof buf, "{\"type\":\"control_response\",\"response\":{\"subtype\":\"success\",\"request_id\":\"%s\",\"response\":{\"canRewind\":false,\"error\":\"File checkpointing is not enabled\"}}}", id);
            else {
                if (!strstr(line, "\"dry_run\":true") && had) remove("touched.txt");   /* it didn't exist then */
                snprintf(buf, sizeof buf, "{\"type\":\"control_response\",\"response\":{\"subtype\":\"success\",\"request_id\":\"%s\",\"response\":{\"canRewind\":true,\"filesChanged\":[%s],\"insertions\":%d,\"deletions\":0}}}",
                         id, had ? "\"touched.txt\"" : "", had ? 1 : 0);
            }
            wr(buf);
        } else if (strstr(line, "\"control_request\"") && strstr(line, "\"initialize\"")) {   /* the Agent SDK's handshake: FAKE_COMMANDS answers with its commands (roadmap 48) */
            if (getenv("FAKE_COMMANDS") || getenv("FAKE_ACCOUNT") || getenv("FAKE_MODELS")) {   /* FAKE_ACCOUNT: the account it's signed in as (roadmap 53), a JSON object; FAKE_MODELS: its models (roadmap 68), a JSON array */
                char id[64] = "?", *q = strstr(line, "\"request_id\":\"");
                if (q) { q += 14; int k = 0; while (*q && *q != '"' && k < 63) id[k++] = *q++; id[k] = 0; }
                char buf[4000];
                snprintf(buf, sizeof buf, "{\"type\":\"control_response\",\"response\":{\"subtype\":\"success\",\"request_id\":\"%s\",\"response\":{\"commands\":["
                         "{\"name\":\"usage\",\"description\":\"Show plan usage limits\",\"argumentHint\":\"\"},"
                         "{\"name\":\"review-pr\",\"description\":\"Review a pull request against the team's checklist\",\"argumentHint\":\"<number>\"},"
                         "{\"name\":\"compact\",\"description\":\"Clear the conversation but keep a summary in context\",\"argumentHint\":\"<instructions>\"}],\"agents\":[],\"models\":%s%s%s}}}", id, getenv("FAKE_MODELS") ? getenv("FAKE_MODELS") : "[]",
                         getenv("FAKE_ACCOUNT") ? ",\"account\":" : "", getenv("FAKE_ACCOUNT") ? getenv("FAKE_ACCOUNT") : "");
                wr(buf);
            }
        } else if (strstr(line, "\"type\":\"control_response\"")) {   /* an answer to what it asked (FAKE_ASK) */
            snprintf(g_answer, sizeof g_answer, "%s", line);
            SetEvent(have_answer);
        } else if (strstr(line, "\"type\":\"user\"") && getenv("FAKE_RESUME_REFUSE") && strstr(GetCommandLineA(), "--resume-session-at") && !g_refused) {   /* a fork up to there, refused (roadmap 67), as the SDK says */
            g_refused = 1;
            wr("{\"type\":\"result\",\"subtype\":\"error_during_execution\",\"is_error\":true,\"duration_ms\":5,\"num_turns\":0,\"result\":\"Resume rejected by --resume-drops-turn: the session took a queued message in that turn\",\"session_id\":\"fake-forked\",\"total_cost_usd\":0}");
        } else if (strstr(line, "\"type\":\"user\"")) {
            if (strstr(line, "touch a file")) { FILE *tf = fopen("touched.txt", "w"); if (tf) { fputs("touched\n", tf); fclose(tf); } }   /* a real change in the turn (undo, the change summary) */
            { FILE *lf = fopen("fake_claude_msgs.txt", "a");
              if (lf) { int imgs = 0; const char *q = line; while ((q = strstr(q, "\"type\":\"image\""))) { imgs++; q++; }
                        const char *d = strstr(line, "\"data\":\""); size_t dl = 0; if (d) { d += 8; while (d[dl] && d[dl] != '"') dl++; }
                        const char *mt = strstr(line, "\"media_type\":\"");
                        fprintf(lf, "user message: %d image block(s), first base64 %zu chars, media %.12s, has text %d\n", imgs, dl, mt ? mt + 14 : "-", strstr(line, "\"type\":\"text\"") != NULL || !imgs);
                        { const char *tx = strstr(line, "\"text\":\""); if (!tx) tx = strstr(line, "\"content\":\""); if (tx) fprintf(lf, "  text: %.300s\n", tx); }
                        fclose(lf); } }
            free(g_last_full); g_last_full = strdup(line);
            { const char *tx = strstr(line, "\"text\":\""); if (!tx) tx = strstr(line, "\"content\":\""); snprintf(g_last_text, sizeof g_last_text, "%.200s", tx ? tx : ""); }   /* (what it was asked last) */
            { const char *uq = strstr(line, "\"uuid\":\""); int k = 0; g_last_uuid[0] = 0; if (uq) { uq += 8; while (*uq && *uq != '"' && k < 63) g_last_uuid[k++] = *uq++; g_last_uuid[k] = 0; } }   /* (its uuid: a declined request names it, roadmap 72) */
            if (strstr(line, "\"priority\":\"next\"")) {   /* a message while it works (roadmap 61): taken into this turn, as the SDK says */
                const char *tx = strstr(line, "\"content\":\"");
                snprintf(g_steer, sizeof g_steer, "%.150s", tx ? tx + 11 : "");
                char *e = strchr(g_steer, '"');
                if (e) *e = 0;
                snprintf(g_steer_uuid, sizeof g_steer_uuid, "%s", g_last_uuid);
                g_steer_in = 0;
                if (g_steer_uuid[0]) lifecycle(g_steer_uuid, "queued");
                continue;
            }
            InterlockedIncrement(&pending_msgs);
            SetEvent(have_msg);
        }
    }
    ExitProcess(0);
    return 0;
}
static int reply_file_has(const char *what)   /* whether FAKE_REPLY_FILE says it (a canned answer then yields to it) */
{
    const char *f = getenv("FAKE_REPLY_FILE");
    FILE *rf = f ? fopen(f, "rb") : NULL;
    if (!rf) return 0;
    char buf[4096];
    size_t n = fread(buf, 1, sizeof buf - 1, rf);
    fclose(rf);
    buf[n] = 0;
    return strstr(buf, what) != NULL;
}
int main(void) {
#ifndef _WIN32
    {   /* what it was started with: /proc/self/cmdline, NULs between the arguments */
        FILE *c = fopen("/proc/self/cmdline", "rb"), *a = fopen("fake_claude_args.txt", "a");
        if (c && a) { int ch; while ((ch = fgetc(c)) != EOF) fputc(ch ? ch : ' ', a); fputc('\n', a); }
        if (c) fclose(c);
        if (a) fclose(a);
    }
#endif
    if (strstr(GetCommandLineA(), " --version")) { printf("fake-claude 1.0.0\n"); return 0; }
    if (strstr(GetCommandLineA(), " auth status")) {   /* the sign-in (roadmap 32): FAKE_AUTH_JSON, as Claude Code 2.1.318 prints it */
        printf("%s\n", getenv("FAKE_AUTH_JSON") ? getenv("FAKE_AUTH_JSON") : "{\"loggedIn\": true, \"authMethod\": \"claude.ai\", \"loginExpiresAt\": null}");
        return 0;
    }
    if (getenv("FAKE_FAIL_START")) { fprintf(stderr, "%s\n    at main (cli.js:1:1)\n", getenv("FAKE_FAIL_START")); fflush(stderr); return getenv("FAKE_FAIL_CODE") ? atoi(getenv("FAKE_FAIL_CODE")) : 1; }   /* (FAKE_FAIL_CODE: 126, an install npm 12 left unfinished: roadmap 165) */   /* as claude -p does since 2.1.314 */
    InitializeCriticalSection(&out_lock);
    {   /* where it compacts, from its --settings (roadmap 86): its window, or auto-compact off */
        const char *cl = GetCommandLineA(), *w = strstr(cl, "autoCompactWindow"), *e = strstr(cl, "autoCompactEnabled");
        if (w) { w += 17; while (*w && strchr("\\\": ", *w)) w++; g_ac_win = atof(w); }
        if (e) { e += 18; while (*e && strchr("\\\": ", *e)) e++; if (!strncmp(e, "false", 5)) g_ac_on = 0; }
    }
    { const char *f = strstr(GetCommandLineA(), "fastMode"); if (f) { f += 8; while (*f && strchr("\\\": ", *f)) f++; g_fast_opt = !strncmp(f, "true", 4); } }
    { FILE *a = fopen("fake_claude_args.txt", "a"); if (a) { fprintf(a, "%s\n", GetCommandLineA()); fclose(a); } }
    {   /* it won't start, for the reason its folder's fake_startup_failure names (roadmap 84), as Claude Code 2.1.332+ says it:
         * stderr, and a result only with CLAUDE_CODE_STARTUP_FAILURE_RESULTS (config_file_invalid always); "resume_old":
         * a conversation it doesn't have, as before 2.1.334 (no reason); the resume ones only when it's resuming */
        char *why = slurp("fake_startup_failure"), *cl = GetCommandLineA(), sid[80] = "";
        if (why) { char *e = why + strcspn(why, "\r\n"); *e = 0; }
        const char *rs = cl ? strstr(cl, "--resume ") : NULL;
        if (rs) sscanf(rs + 9 + (rs[9] == '"'), "%79[^ \"]", sid);
        int resume = why && (!strcmp(why, "resume_target_not_found") || !strcmp(why, "resume_old") || !strcmp(why, "account_switch"));
        if (why && !strcmp(why, "account_switch") && strstr(cl, "--allow-account-switch")) { free(why); why = NULL; }   /* (another account's conversation, gone on with: roadmap 163) */
        if (why && *why && (!resume || sid[0])) {
            char words[600], extra[600] = "", line[2000];
            const char *reason = !strcmp(why, "resume_old") ? NULL : why;
            if (!strcmp(why, "account_switch")) { snprintf(words, sizeof words, "This conversation was started with another account. To continue it with this one, run claude with --allow-account-switch."); reason = "account_switch_unconfirmed"; }   /* (Claude Code 2.1.341, as c3code expects it: roadmap 163) */
            else if (resume) snprintf(words, sizeof words, "No conversation found with session ID: %s", sid);
            else if (!strcmp(why, "cwd_unavailable")) snprintf(words, sizeof words, "The current directory no longer exists (it was deleted or moved). Start Claude Code from an existing directory.");
            else if (!strcmp(why, "shell_tool_missing")) snprintf(words, sizeof words, "Claude Code on Windows requires git-bash (https://git-scm.com/downloads/win).");
            else if (!strcmp(why, "config_file_invalid")) {
                snprintf(words, sizeof words, "Configuration error in C:\\\\fake\\\\.claude.json: JSON Parse error: Expected '}'");
                snprintf(extra, sizeof extra, ",\"invalid_config_file\":{\"path\":\"C:\\\\fake\\\\.claude.json\",\"is_global\":true,\"backup_searched\":true,\"backup_path\":\"C:\\\\fake\\\\backups\\\\.claude.json.backup.1\"}");
            } else snprintf(words, sizeof words, "Claude Code couldn't start (%s).", why);
            fprintf(stderr, "%s\n", words);
            fflush(stderr);
            if (getenv("CLAUDE_CODE_STARTUP_FAILURE_RESULTS") || !strcmp(why, "config_file_invalid") || resume) {
                char r[200] = "";
                if (reason) snprintf(r, sizeof r, ",\"startup_failure_reason\":\"%s\"", reason);
                snprintf(line, sizeof line, "{\"type\":\"result\",\"subtype\":\"error_during_execution\",\"duration_ms\":0,\"is_error\":true,\"num_turns\":0,\"session_id\":\"fake-start\",\"total_cost_usd\":0,\"errors\":[\"%s\"]%s%s}\n", words, r, extra);
                fputs(line, stdout);
                fflush(stdout);
            }
            return 1;
        }
        free(why);
    }
    {   /* a local model's environment, as it was started with it (work/local_models) */
        static const char *const ev[] = { "ANTHROPIC_BASE_URL", "ANTHROPIC_AUTH_TOKEN", "ANTHROPIC_MODEL", "CLAUDE_CODE_DISABLE_NONESSENTIAL_TRAFFIC", "C3_LOCAL_API_KEY", "OPENAI_BASE_URL", "CLAUDE_CODE_ENABLE_SDK_FILE_CHECKPOINTING", NULL };
        FILE *ef = NULL;
        for (int k = 0; ev[k]; k++) if (getenv(ev[k])) { if (!ef) ef = fopen("fake_env.txt", "a"); if (ef) fprintf(ef, "%s=%s\n", ev[k], getenv(ev[k])); }
        if (ef) fclose(ef);
    }
    have_msg = CreateEventW(NULL, FALSE, FALSE, NULL);
    have_answer = CreateEventW(NULL, FALSE, FALSE, NULL);
    if (getenv("FAKE_MCP"))   /* its MCP servers, one needing signing in and one that didn't start (roadmap 45) */
        wr("{\"type\":\"system\",\"subtype\":\"init\",\"session_id\":\"sess-fake\",\"model\":\"claude-opus-5-5\",\"mcp_servers\":[{\"name\":\"github\",\"status\":\"needs-auth\"},{\"name\":\"db\",\"status\":\"failed\",\"error\":\"spawn psql-mcp ENOENT\"},{\"name\":\"docs\",\"status\":\"connected\"}]}");
    else
    wr("{\"type\":\"system\",\"subtype\":\"init\",\"session_id\":\"sess-fake\",\"model\":\"claude-opus-5-5\"}");
    if (getenv("FAKE_WARNINGS")) {   /* its own notices (roadmap 63): as the SDK's types say */
        wr("{\"type\":\"system\",\"subtype\":\"notification\",\"key\":\"update\",\"text\":\"Claude Code 2.1.333 is available\",\"priority\":\"low\",\"uuid\":\"n1\",\"session_id\":\"sess-fake\"}");
        wr("{\"type\":\"system\",\"subtype\":\"notification\",\"key\":\"settings\",\"text\":\"Your settings.json has an invalid permissions rule and it was skipped\",\"priority\":\"high\",\"uuid\":\"n2\",\"session_id\":\"sess-fake\"}");
    }
    CreateThread(NULL, 0, reader, NULL, 0, NULL);
    int n = 0;
    for (;;) {
        InterlockedExchange(&g_in_turn, 0);
        WaitForSingleObject(have_msg, INFINITE);
        while (InterlockedCompareExchange(&pending_msgs, 0, 0) > 0) {
            InterlockedDecrement(&pending_msgs);
            n++;
            InterlockedExchange(&g_in_turn, 1);
            InterlockedExchange(&interrupted, 0);
            if (getenv("FAKE_ASK") && strstr(GetCommandLineA(), "--permission-prompt-tool stdio")) {   /* it asks c3code to run a command (roadmap 36), as Claude Code does */
                char rq[1024];
                snprintf(rq, sizeof rq, "{\"type\":\"control_request\",\"request_id\":\"perm-%d\",\"request\":{\"subtype\":\"can_use_tool\",\"tool_name\":\"Bash\",\"input\":{\"command\":\"%s\",\"description\":\"runs it\"},"
                         "\"decision_reason\":\"Command not in allowlist\",\"decision_reason_type\":\"%s\",\"permission_suggestions\":[{\"type\":\"addRules\",\"rules\":[{\"toolName\":\"Bash\",\"ruleContent\":\"%s\"}],\"behavior\":\"allow\",\"destination\":\"localSettings\"}],\"tool_use_id\":\"tu_p%d\"}}",
                         n, getenv("FAKE_ASK"), getenv("FAKE_ASK_KIND") ? getenv("FAKE_ASK_KIND") : "rule", getenv("FAKE_ASK"), n);
                ResetEvent(have_answer);
                g_answer[0] = 0;
                wr(rq);
                if (getenv("FAKE_ASK_WITHDRAW")) {   /* it stops waiting (as after an interrupt) */
                    Sleep((DWORD)atoi(getenv("FAKE_ASK_WITHDRAW")));
                    snprintf(rq, sizeof rq, "{\"type\":\"control_cancel_request\",\"request_id\":\"perm-%d\"}", n);
                    wr(rq);
                } else WaitForSingleObject(have_answer, 60000);
                char said[300];
                snprintf(said, sizeof said, "{\"type\":\"assistant\",\"message\":{\"content\":[{\"type\":\"text\",\"text\":\"Permission for %s: %s.\"}]}}", getenv("FAKE_ASK"),
                         !g_answer[0] ? "withdrawn" : strstr(g_answer, "\"behavior\":\"deny\"") ? "denied" : strstr(g_answer, "updatedPermissions") ? "allowed with its rule" : strstr(g_answer, "\"updatedInput\"") ? "allowed" : "a broken answer");
                wr(said);
            }
            if (getenv("FAKE_ELICIT")) {   /* an MCP server asks, through it (roadmap 38): "form" or "url"; FAKE_ELICIT_WITHDRAW: it stops waiting */
                char rq[1500], said[600], act[16] = "?", env[16] = "-", port[16] = "-", note[16] = "-";
                if (!strcmp(getenv("FAKE_ELICIT"), "url"))
                    snprintf(rq, sizeof rq, "{\"type\":\"control_request\",\"request_id\":\"el-%d\",\"request\":{\"subtype\":\"elicitation\",\"mcp_server_name\":\"github\",\"message\":\"Sign in to GitHub to go on.\",\"mode\":\"url\",\"url\":\"https://github.com/login/device\",\"elicitation_id\":\"e%d\"}}", n, n);
                else
                    snprintf(rq, sizeof rq, "{\"type\":\"control_request\",\"request_id\":\"el-%d\",\"request\":{\"subtype\":\"elicitation\",\"mcp_server_name\":\"deploy\",\"message\":\"Where should it deploy?\",\"mode\":\"form\","
                             "\"requested_schema\":{\"type\":\"object\",\"properties\":{\"port\":{\"type\":\"integer\",\"title\":\"Port\",\"minimum\":1,\"maximum\":65535,\"default\":8080},\"env\":{\"type\":\"string\",\"title\":\"Environment\",\"enum\":[\"dev\",\"prod\"],\"enumNames\":[\"Development\",\"Production\"]},"
                             "\"notify\":{\"type\":\"boolean\",\"title\":\"Tell the team\"}},\"required\":[\"env\",\"port\"]},\"property_order\":[\"env\",\"port\",\"notify\"]}}", n);
                ResetEvent(have_answer);
                g_answer[0] = 0;
                wr(rq);
                if (getenv("FAKE_ELICIT_COMPLETE")) {   /* the server confirms its link is done (roadmap 50), FAKE_ELICIT_COMPLETE ms on; then the answer c3code sends for you */
                    Sleep((DWORD)atoi(getenv("FAKE_ELICIT_COMPLETE")));
                    snprintf(rq, sizeof rq, "{\"type\":\"system\",\"subtype\":\"elicitation_complete\",\"mcp_server_name\":\"github\",\"elicitation_id\":\"e%d\",\"uuid\":\"u\",\"session_id\":\"s\"}", n);
                    wr(rq);
                    WaitForSingleObject(have_answer, 60000);
                } else
if (getenv("FAKE_ELICIT_WITHDRAW")) { Sleep((DWORD)atoi(getenv("FAKE_ELICIT_WITHDRAW"))); snprintf(rq, sizeof rq, "{\"type\":\"control_cancel_request\",\"request_id\":\"el-%d\"}", n); wr(rq); }
                else WaitForSingleObject(have_answer, 60000);
                const char *k;
                if ((k = strstr(g_answer, "\"action\":\""))) sscanf(k + 10, "%15[^\"]", act);
                if ((k = strstr(g_answer, "\"env\":\""))) sscanf(k + 7, "%15[^\"]", env);
                if ((k = strstr(g_answer, "\"port\":"))) sscanf(k + 7, "%15[0-9]", port);
                if ((k = strstr(g_answer, "\"notify\":"))) sscanf(k + 9, "%15[a-z]", note);
                snprintf(said, sizeof said, "{\"type\":\"assistant\",\"message\":{\"content\":[{\"type\":\"text\",\"text\":\"The MCP server got: %s env=%s port=%s notify=%s.\"}]}}", g_answer[0] ? act : "nothing", env, port, note);
                wr(said);
            }
            if (getenv("FAKE_QUESTION") && strstr(GetCommandLineA(), "--permission-prompt-tool stdio")) {   /* Claude's own questions (AskUserQuestion, roadmap 39); FAKE_QUESTION_WITHDRAW: it stops waiting */
                char rq[1500], said[1500], ans[700] = "none";
                snprintf(rq, sizeof rq, "{\"type\":\"control_request\",\"request_id\":\"q-%d\",\"request\":{\"subtype\":\"can_use_tool\",\"tool_name\":\"AskUserQuestion\",\"input\":{\"questions\":["
                         "{\"question\":\"Which database should the app use?\",\"header\":\"Database\",\"options\":[{\"label\":\"Postgres\",\"description\":\"A server, for many users\"},{\"label\":\"SQLite\",\"description\":\"One file, for one user\"}],\"multiSelect\":false},"
                         "{\"question\":\"Which checks should run before each commit?\",\"header\":\"Checks\",\"options\":[{\"label\":\"Tests\",\"description\":\"The unit tests\"},{\"label\":\"Lint\",\"description\":\"Style\"},{\"label\":\"Types\",\"description\":\"The type checker\"}],\"multiSelect\":true}]},"
                         "\"permission_suggestions\":[],\"tool_use_id\":\"tu_q%d\"}}", n, n);
                ResetEvent(have_answer);
                g_answer[0] = 0;
                wr(rq);
                if (getenv("FAKE_QUESTION_WITHDRAW")) { Sleep((DWORD)atoi(getenv("FAKE_QUESTION_WITHDRAW"))); snprintf(rq, sizeof rq, "{\"type\":\"control_cancel_request\",\"request_id\":\"q-%d\"}", n); wr(rq); }
                else WaitForSingleObject(have_answer, 60000);
                const char *k = strstr(g_answer, "\"answers\":{"), *m = strstr(g_answer, "\"message\":\"");
                if (k) { const char *e = strchr(k, '}'); size_t L = e ? (size_t)(e - k - 11) : 0; if (L >= sizeof ans) L = sizeof ans - 1; memcpy(ans, k + 11, L); ans[L] = 0; }
                for (char *c = ans; *c; c++) if (*c == '"') *c = '\'';
                char msg[300] = "";
                if (m) { sscanf(m + 11, "%299[^\"]", msg); }
                snprintf(said, sizeof said, "{\"type\":\"assistant\",\"message\":{\"content\":[{\"type\":\"text\",\"text\":\"Claude's question: %s%s answers=%s%s%s.\"}]}}",
                         !g_answer[0] ? "withdrawn" : strstr(g_answer, "\"behavior\":\"deny\"") ? "denied" : strstr(g_answer, "\"behavior\":\"allow\"") ? "allowed" : "a broken answer",
                         strstr(g_answer, "\"questions\":[{") ? " with its questions," : "", ans, msg[0] ? " message=" : "", msg);
                wr(said);
            }
            if (getenv("FAKE_PLAN") && strstr(GetCommandLineA(), "--permission-prompt-tool stdio")) {   /* its plan, to approve (ExitPlanMode, roadmap 40), as Claude Code 2.1.332 asks: the plan added to the input; FAKE_PLAN=1 suggests acceptEdits, "none" no mode */
                char rq[2000], said[1200], msg[400] = "";
                int sug = strcmp(getenv("FAKE_PLAN"), "none") != 0;
                snprintf(rq, sizeof rq, "{\"type\":\"control_request\",\"request_id\":\"pl-%d\",\"request\":{\"subtype\":\"can_use_tool\",\"tool_name\":\"ExitPlanMode\",\"input\":{\"plan\":\"## Add a notes table\\n\\n1. Create `notes` with an id and the text.\\n2. Add a test that saves one.\\n3. Run the tests.\",\"planFilePath\":\"C:\\\\Users\\\\me\\\\.claude\\\\plans\\\\p%d.md\"},"
                         "\"permission_suggestions\":%s,\"tool_use_id\":\"tu_pl%d\"}}", n, n, sug ? "[{\"type\":\"setMode\",\"mode\":\"acceptEdits\",\"destination\":\"session\"}]" : "[]", n);
                ResetEvent(have_answer);
                g_answer[0] = 0;
                wr(rq);
                WaitForSingleObject(have_answer, 60000);
                const char *m = strstr(g_answer, "\"message\":\"");
                if (m) sscanf(m + 11, "%399[^\"]", msg);
                int with_mode = strstr(g_answer, "\"setMode\"") != NULL;
                if (with_mode) wr("{\"type\":\"system\",\"subtype\":\"status\",\"status\":null,\"permissionMode\":\"acceptEdits\"}");   /* (its mode now, as Claude Code says it) */
                snprintf(said, sizeof said, "{\"type\":\"assistant\",\"message\":{\"content\":[{\"type\":\"text\",\"text\":\"The plan: %s%s%s%s.\"}]}}",
                         !g_answer[0] ? "no answer" : strstr(g_answer, "\"behavior\":\"deny\"") ? "sent back" : with_mode ? "approved, then acceptEdits" : strstr(g_answer, "\"behavior\":\"allow\"") ? "approved" : "a broken answer",
                         strstr(g_answer, "\"plan\":\"## Add a notes table") ? " with the plan" : "", msg[0] ? ": " : "", msg);
                wr(said);
            }
            if (getenv("FAKE_MEMORY"))   /* the memories it recalled for the turn (roadmap 50) */
                wr("{\"type\":\"system\",\"subtype\":\"memory_recall\",\"mode\":\"select\",\"memories\":[{\"path\":\"C:\\\\Users\\\\me\\\\.claude\\\\memory\\\\style.md\",\"scope\":\"personal\"},{\"path\":\"C:\\\\team\\\\review-rules.md\",\"scope\":\"team\"}],\"uuid\":\"u\",\"session_id\":\"s\"}");
            if (strstr(g_last_text, "/clear")) {   /* the conversation starts again (roadmap 49): a new id, and the turn's end */
                wr("{\"type\":\"conversation_reset\",\"new_conversation_id\":\"sess-after-clear\",\"uuid\":\"sess-after-clear\",\"session_id\":\"sess-fake\",\"trigger\":\"clear\"}");
                wr("{\"type\":\"result\",\"subtype\":\"success\",\"is_error\":false,\"result\":\"\",\"total_cost_usd\":0,\"duration_ms\":5,\"session_id\":\"sess-after-clear\"}");
                continue;
            }
            if (strstr(g_last_text, "/usage")) {   /* a command it answers itself (roadmap 48): its answer, then the turn's end, no reply */
                wr("{\"type\":\"system\",\"subtype\":\"local_command_output\",\"content\":\"\\u001b[1mPlan usage\\u001b[0m\\n5-hour limit: 42% used\\nWeekly limit: 10% used\\n\",\"uuid\":\"u\",\"session_id\":\"s\"}");
                wr("{\"type\":\"result\",\"subtype\":\"success\",\"is_error\":false,\"result\":\"\",\"total_cost_usd\":0,\"duration_ms\":5,\"session_id\":\"s\"}");
                continue;
            }
            if (strstr(g_last_text, "You keep this repository's AGENTS.md") && !reply_file_has("\"rule\"")) {   /* the project notes helper (roadmap 118): two rules, one a line (a reply file with rules answers instead: the desktop suite's) */
                wr("{\"type\":\"assistant\",\"message\":{\"content\":[{\"type\":\"text\",\"text\":\"{\\\"rule\\\": \\\"Run npm run lint before committing.\\\"}\\n{\\\"rule\\\": \\\"The port is set in src/app.js.\\\"}\"}]},\"session_id\":\"sess-fake\"}");
                wr("{\"type\":\"result\",\"subtype\":\"success\",\"is_error\":false,\"result\":\"{\\\"rule\\\": \\\"Run npm run lint before committing.\\\"}\\n{\\\"rule\\\": \\\"The port is set in src/app.js.\\\"}\",\"total_cost_usd\":0,\"duration_ms\":5,\"session_id\":\"sess-fake\"}");
                continue;
            }
            if (strstr(g_last_text, "say nothing to report")) {   /* a scheduled automation with nothing worth a look (roadmap 114): narrated, then the marker */
                wr("{\"type\":\"assistant\",\"message\":{\"content\":[{\"type\":\"text\",\"text\":\"I looked at the issues.\\nNOTHING_TO_REPORT\"}]},\"session_id\":\"sess-fake\"}");
                wr("{\"type\":\"result\",\"subtype\":\"success\",\"is_error\":false,\"result\":\"I looked at the issues.\\nNOTHING_TO_REPORT\",\"total_cost_usd\":0,\"duration_ms\":5,\"session_id\":\"sess-fake\"}");
                continue;
            }
            if (strstr(g_last_text, "clear brief for a coding agent")) {   /* the prompt sharpener's helper (roadmap 112): a brief, fenced as a model sometimes does */
                wr("{\"type\":\"assistant\",\"message\":{\"content\":[{\"type\":\"text\",\"text\":\"```\\nFind where the project sets the port.\\n\\nAcceptance criteria:\\n- the port is named, with its file\\n```\"}]},\"session_id\":\"sess-fake\"}");
                wr("{\"type\":\"result\",\"subtype\":\"success\",\"is_error\":false,\"result\":\"```\\nFind where the project sets the port.\\n\\nAcceptance criteria:\\n- the port is named, with its file\\n```\",\"total_cost_usd\":0,\"duration_ms\":5,\"session_id\":\"sess-fake\"}");
                continue;
            }
            if (strstr(g_last_text, "Triage these tickets against this codebase")) {   /* a triage batch (roadmap 141): a JSON line for each ticket, P0 for a crash, P1 for "fails" */
                char out[16000] = "```jsonl\\n";
                size_t n = strlen(out);
                const char *full = g_last_full ? g_last_full : "";   /* (its newlines JSON-escaped: \n as two characters) */
                for (const char *q = strstr(full, "\\n---\\n#"); q; q = strstr(q + 7, "\\n---\\n#")) {
                    const char *idp = q + 8, *sp = strchr(idp, ' '), *nl = strstr(idp, "\\n");
                    if (!sp || (nl && nl < sp)) continue;
                    char id[32], title[200];
                    snprintf(id, sizeof id, "%.*s", (int)(sp - idp) < 31 ? (int)(sp - idp) : 31, idp);
                    size_t tl = nl && nl > sp ? (size_t)(nl - sp - 1) : strlen(sp + 1);
                    snprintf(title, sizeof title, "%.*s", (int)(tl < 150 ? tl : 150), sp + 1);
                    for (char *c = title; *c; c++) if (*c == '"' || *c == '\\') *c = '\'';
                    const char *pr = strstr(title, "rash") ? "P0" : strstr(title, "fails") ? "P1" : "P2";
                    n += (size_t)snprintf(out + n, sizeof out - n, "{\\\"id\\\":\\\"%s\\\",\\\"title\\\":\\\"%s\\\",\\\"type\\\":\\\"bug\\\",\\\"priority\\\":\\\"%s\\\",\\\"area\\\":\\\"server\\\",\\\"effort\\\":\\\"S\\\",\\\"duplicate_of\\\":null,\\\"next\\\":\\\"Look at it.\\\"}\\n", id, title, pr);
                }
                snprintf(out + n, sizeof out - n, "```");
                char line[20000];
                snprintf(line, sizeof line, "{\"type\":\"assistant\",\"message\":{\"content\":[{\"type\":\"text\",\"text\":\"%s\"}]},\"session_id\":\"sess-fake\"}", out);
                wr(line);
                snprintf(line, sizeof line, "{\"type\":\"result\",\"subtype\":\"success\",\"is_error\":false,\"result\":\"%s\",\"total_cost_usd\":0,\"duration_ms\":5,\"session_id\":\"sess-fake\"}", out);
                wr(line);
                continue;
            }
            if (strstr(g_last_text, "just answer, no tools")) {   /* a turn that only answers (roadmap 138: nothing to replay) */
                wr("{\"type\":\"assistant\",\"message\":{\"content\":[{\"type\":\"text\",\"text\":\"Here is my answer.\"}]},\"session_id\":\"sess-fake\"}");
                wr("{\"type\":\"result\",\"subtype\":\"success\",\"is_error\":false,\"result\":\"Here is my answer.\",\"total_cost_usd\":0,\"duration_ms\":5,\"session_id\":\"sess-fake\"}");
                continue;
            }
            if (strstr(g_last_text, "change the port and test it")) {   /* a turn to replay (roadmap 138): an edit, then a command, each with what came back */
                wr("{\"type\":\"assistant\",\"message\":{\"content\":[{\"type\":\"tool_use\",\"id\":\"tu_rp1\",\"name\":\"Edit\",\"input\":{\"file_path\":\"src/app.js\",\"old_string\":\"const port = 3000;\",\"new_string\":\"const port = 8080;\"}}]},\"session_id\":\"sess-fake\"}");
                wr("{\"type\":\"user\",\"message\":{\"content\":[{\"type\":\"tool_result\",\"tool_use_id\":\"tu_rp1\",\"content\":\"The file src/app.js has been updated.\"}]},\"session_id\":\"sess-fake\"}");
                wr("{\"type\":\"assistant\",\"message\":{\"content\":[{\"type\":\"tool_use\",\"id\":\"tu_rp2\",\"name\":\"Bash\",\"input\":{\"command\":\"npm test\"}}]},\"session_id\":\"sess-fake\"}");
                wr("{\"type\":\"user\",\"message\":{\"content\":[{\"type\":\"tool_result\",\"tool_use_id\":\"tu_rp2\",\"content\":\"3 passing\"}]},\"session_id\":\"sess-fake\"}");
                wr("{\"type\":\"assistant\",\"message\":{\"content\":[{\"type\":\"text\",\"text\":\"The port is 8080 now, and the tests pass.\"}]},\"session_id\":\"sess-fake\"}");
                wr("{\"type\":\"result\",\"subtype\":\"success\",\"is_error\":false,\"result\":\"The port is 8080 now, and the tests pass.\",\"total_cost_usd\":0.001,\"duration_ms\":5,\"session_id\":\"sess-fake\"}");
                continue;
            }
            if (strstr(g_last_text, "run the failing build")) {   /* a step that fails (roadmap 109): its error, for "Ask the agent to fix this" */
                wr("{\"type\":\"assistant\",\"message\":{\"content\":[{\"type\":\"tool_use\",\"id\":\"tu_build\",\"name\":\"Bash\",\"input\":{\"command\":\"npm run build\"}}]},\"session_id\":\"sess-fake\"}");
                wr("{\"type\":\"user\",\"message\":{\"content\":[{\"type\":\"tool_result\",\"tool_use_id\":\"tu_build\",\"content\":\"npm ERR! build failed: src/app.js:2 SyntaxError: Unexpected token\",\"is_error\":true}]},\"session_id\":\"sess-fake\"}");
                wr("{\"type\":\"assistant\",\"message\":{\"content\":[{\"type\":\"text\",\"text\":\"The build failed.\"}]},\"session_id\":\"sess-fake\"}");
                wr("{\"type\":\"result\",\"subtype\":\"success\",\"is_error\":false,\"result\":\"The build failed.\",\"total_cost_usd\":0.001,\"duration_ms\":5,\"session_id\":\"sess-fake\"}");
                continue;
            }
            if (strstr(g_last_text, "run the tests, unchecked")) {   /* what Auto mode couldn't check (roadmap 106) ("unchecked" alone is in the loops' own prompts), as 2.1.337 says it: the reply, and the steps that didn't run */
                wr("{\"type\":\"assistant\",\"message\":{\"content\":[{\"type\":\"text\",\"text\":\"I tried to run the tests but couldn't.\"}]},\"session_id\":\"sess-fake\"}");
                wr("{\"type\":\"result\",\"subtype\":\"success\",\"is_error\":true,\"result\":\"I tried to run the tests but couldn't.\",\"errors\":[\"Auto mode could not check some actions Claude tried, so they did not run: Bash (2 calls), Write. To run them, use another permission mode. [auto_mode_unchecked]\"],"
                   "\"permission_denials\":[{\"tool_name\":\"Bash\",\"tool_use_id\":\"tu1\",\"tool_input\":{\"command\":\"npm test\"},\"auto_mode_unchecked\":\"no_check_in_session\"},{\"tool_name\":\"Bash\",\"tool_use_id\":\"tu2\",\"tool_input\":{\"command\":\"npm run lint\"},\"auto_mode_unchecked\":\"no_check_in_session\"},"
                   "{\"tool_name\":\"Write\",\"tool_use_id\":\"tu3\",\"tool_input\":{\"file_path\":\"/tmp/x\"},\"auto_mode_unchecked\":\"no_check_in_session\"},{\"tool_name\":\"Edit\",\"tool_use_id\":\"tu4\",\"tool_input\":{}}],\"total_cost_usd\":0.001,\"duration_ms\":5,\"session_id\":\"sess-fake\"}");
                continue;
            }
            if (strstr(g_last_text, "refuse this")) {   /* declined, and no other model takes it (roadmap 72), as the SDK says */
                char rb[700];
                snprintf(rb, sizeof rb, "{\"type\":\"system\",\"subtype\":\"model_refusal_no_fallback\",\"original_model\":\"claude-opus-5-5\",\"request_id\":\"req_1\",\"api_refusal_category\":\"cyber\",\"api_refusal_explanation\":\"It asked for working malware\",\"refused_user_message_uuid\":%s%s%s,\"content\":\"\",\"uuid\":\"r-1\",\"session_id\":\"sess-fake\"}",
                         g_last_uuid[0] ? "\"" : "", g_last_uuid[0] ? g_last_uuid : "null", g_last_uuid[0] ? "\"" : "");
                wr(rb);
                wr("{\"type\":\"result\",\"subtype\":\"success\",\"is_error\":false,\"stop_reason\":\"refusal\",\"result\":\"\",\"total_cost_usd\":0,\"duration_ms\":5,\"session_id\":\"sess-fake\"}");
                continue;
            }
            if (strstr(g_last_text, "decline this")) {   /* declined, and another model takes it (roadmap 72): the reply it began, taken back */
                wr("{\"type\":\"assistant\",\"uuid\":\"a-partial\",\"message\":{\"content\":[{\"type\":\"text\",\"text\":\"Sure, the first step is\"}]},\"session_id\":\"sess-fake\"}");
                wr("{\"type\":\"system\",\"subtype\":\"model_refusal_fallback\",\"trigger\":\"refusal\",\"direction\":\"retry\",\"scope\":\"session\",\"original_model\":\"claude-opus-5-5\",\"fallback_model\":\"claude-sonnet-5-5\",\"request_id\":\"req_2\",\"retracted_message_uuids\":[\"a-partial\"],\"content\":\"\",\"uuid\":\"f-1\",\"session_id\":\"sess-fake\"}");
                wr("{\"type\":\"assistant\",\"uuid\":\"a-new\",\"message\":{\"content\":[{\"type\":\"text\",\"text\":\"Here is a safer way to do it.\"}]},\"session_id\":\"sess-fake\"}");
                wr("{\"type\":\"result\",\"subtype\":\"success\",\"is_error\":false,\"result\":\"Here is a safer way to do it.\",\"total_cost_usd\":0,\"duration_ms\":5,\"session_id\":\"sess-fake\"}");
                continue;
            }
            if (getenv("FAKE_AGENT_ERROR")) {   /* an error code (roadmap 53), as Claude Code writes it: a synthetic reply with error, and an error result */
                char eb[900];
                snprintf(eb, sizeof eb, "{\"type\":\"assistant\",\"message\":{\"id\":\"m\",\"model\":\"<synthetic>\",\"role\":\"assistant\",\"type\":\"message\",\"content\":[{\"type\":\"text\",\"text\":\"Your credit balance is too low to access the Anthropic API.\"}]},\"error\":\"%s\",\"session_id\":\"sess-fake\"}", getenv("FAKE_AGENT_ERROR"));
                wr(eb);
                wr("{\"type\":\"result\",\"subtype\":\"success\",\"is_error\":true,\"result\":\"Your credit balance is too low to access the Anthropic API.\",\"total_cost_usd\":0,\"duration_ms\":3,\"session_id\":\"sess-fake\"}");
                continue;
            }
            if (getenv("FAKE_SIGNED_OUT")) {   /* signed out (roadmap 51), as Claude Code 2.1.332 says it: a synthetic reply with error, and an error result */
                wr("{\"type\":\"assistant\",\"message\":{\"id\":\"m\",\"model\":\"<synthetic>\",\"role\":\"assistant\",\"stop_reason\":\"stop_sequence\",\"type\":\"message\",\"content\":[{\"type\":\"text\",\"text\":\"Failed to authenticate: OAuth session expired and could not be refreshed\"}]},\"error\":\"authentication_failed\",\"session_id\":\"sess-fake\"}");
                wr("{\"type\":\"result\",\"subtype\":\"success\",\"is_error\":true,\"duration_api_ms\":0,\"result\":\"Failed to authenticate: OAuth session expired and could not be refreshed\",\"total_cost_usd\":0,\"duration_ms\":3,\"session_id\":\"sess-fake\"}");
                continue;
            }
            if (getenv("FAKE_HOOK") && strstr(GetCommandLineA(), "--include-hook-events")) {   /* hooks (roadmap 47), as Claude Code says them only when asked to: one blocks, one succeeds */
                wr("{\"type\":\"system\",\"subtype\":\"hook_started\",\"hook_id\":\"h1\",\"hook_name\":\"check-secrets\",\"hook_event\":\"PreToolUse\"}");
                wr("{\"type\":\"system\",\"subtype\":\"hook_response\",\"hook_id\":\"h1\",\"hook_name\":\"check-secrets\",\"hook_event\":\"PreToolUse\",\"output\":\"\",\"stdout\":\"\",\"stderr\":\"Refusing: .env would be committed\\n\",\"exit_code\":2,\"outcome\":\"error\"}");
                wr("{\"type\":\"system\",\"subtype\":\"hook_response\",\"hook_id\":\"h2\",\"hook_name\":\"format\",\"hook_event\":\"PostToolUse\",\"output\":\"\",\"stdout\":\"ok\",\"stderr\":\"\",\"exit_code\":0,\"outcome\":\"success\"}");
            }
            if (strstr(g_last_text, "think hard")) {   /* its thinking, as it goes (roadmap 73): about how much so far, as the SDK's types say */
                static const int tk[] = { 800, 2400, 5100, 7300 };
                for (int k = 0; k < 4; k++) {
                    char tb[300];
                    snprintf(tb, sizeof tb, "{\"type\":\"system\",\"subtype\":\"thinking_tokens\",\"estimated_tokens\":%d,\"estimated_tokens_delta\":%d,\"user_message_uuid\":\"%s\",\"uuid\":\"tt%d\",\"session_id\":\"sess-fake\"}", tk[k], k ? tk[k] - tk[k - 1] : tk[k], g_last_uuid, k);
                    wr(tb);
                    Sleep(1500);
                }
            }
            if (strstr(g_last_text, "use the tools")) {   /* steps whose detail is the tool's own (roadmap 82): inputs as Claude Code 2.1.332's tools take them */
                static const char *const tu[] = {
                    "\"name\":\"Skill\",\"input\":{\"skill\":\"pdf\"}",
                    "\"name\":\"ScheduleWakeup\",\"input\":{\"delaySeconds\":1200,\"reason\":\"watching CI\",\"prompt\":\"check CI\"}",
                    "\"name\":\"CronCreate\",\"input\":{\"cron\":\"0 9 * * 1-5\",\"prompt\":\"check the build\"}",
                    "\"name\":\"SendMessage\",\"input\":{\"to\":\"researcher\",\"message\":\"go on\"}",
                    "\"name\":\"NotebookEdit\",\"input\":{\"notebook_path\":\"analysis.ipynb\",\"new_source\":\"print(1)\"}",
                    "\"name\":\"ExitWorktree\",\"input\":{\"action\":\"keep\"}",
                };
                for (int k = 0; k < 6; k++) {
                    char tb[600];
                    snprintf(tb, sizeof tb, "{\"type\":\"assistant\",\"message\":{\"content\":[{\"type\":\"tool_use\",\"id\":\"tu_own%d\",%s}]}}", k, tu[k]);
                    wr(tb);
                    snprintf(tb, sizeof tb, "{\"type\":\"user\",\"message\":{\"content\":[{\"type\":\"tool_result\",\"tool_use_id\":\"tu_own%d\",\"content\":\"done\"}]}}", k);
                    wr(tb);
                }
            }
            if (getenv("FAKE_PROGRESS")) {   /* what's running now (roadmap 66): a slow step, a hook before it, its seconds so far (as the SDK's types say) */
                wr("{\"type\":\"assistant\",\"message\":{\"content\":[{\"type\":\"tool_use\",\"id\":\"tu_slow\",\"name\":\"Bash\",\"input\":{\"command\":\"npm run build\"}}]}}");
                wr("{\"type\":\"system\",\"subtype\":\"hook_started\",\"hook_id\":\"h9\",\"hook_name\":\"lint\",\"hook_event\":\"PreToolUse\",\"uuid\":\"u1\",\"session_id\":\"s\"}");
                Sleep(1500);   /* its output as it runs (roadmap 92): all of it so far, each time, as Claude Code 2.1.334 says it */
                wr("{\"type\":\"system\",\"subtype\":\"hook_progress\",\"hook_id\":\"h9\",\"hook_name\":\"lint\",\"hook_event\":\"PreToolUse\",\"stdout\":\"src/app.c: ok\\n\",\"stderr\":\"\",\"output\":\"src/app.c: ok\\n\",\"uuid\":\"u3\",\"session_id\":\"s\"}");
                Sleep(1500);
                wr("{\"type\":\"system\",\"subtype\":\"hook_progress\",\"hook_id\":\"h9\",\"hook_name\":\"lint\",\"hook_event\":\"PreToolUse\",\"stdout\":\"src/app.c: ok\\n\",\"stderr\":\"src/net.c: 2 warnings\\n\",\"output\":\"src/app.c: ok\\nsrc/net.c: 2 warnings\\n\",\"uuid\":\"u4\",\"session_id\":\"s\"}");
                Sleep(2000);
                wr("{\"type\":\"system\",\"subtype\":\"hook_response\",\"hook_id\":\"h9\",\"hook_name\":\"lint\",\"hook_event\":\"PreToolUse\",\"output\":\"\",\"stdout\":\"\",\"stderr\":\"\",\"exit_code\":0,\"outcome\":\"success\",\"uuid\":\"u2\",\"session_id\":\"s\"}");
                for (int k = 4; k <= 11; k++) {
                    char pm[300];
                    snprintf(pm, sizeof pm, "{\"type\":\"tool_progress\",\"tool_use_id\":\"tu_slow\",\"tool_name\":\"Bash\",\"parent_tool_use_id\":null,\"elapsed_time_seconds\":%d,\"uuid\":\"p%d\",\"session_id\":\"s\"}", k, k);
                    wr(pm);
                    Sleep(1000);
                }
                wr("{\"type\":\"user\",\"message\":{\"content\":[{\"type\":\"tool_result\",\"tool_use_id\":\"tu_slow\",\"content\":\"built in 12 s\"}]}}");
            }
            if (getenv("FAKE_BG")) {   /* a long command, sent to the background (roadmap 44); it ends after the turn */
                wr("{\"type\":\"assistant\",\"message\":{\"content\":[{\"type\":\"tool_use\",\"id\":\"tu_bg\",\"name\":\"Bash\",\"input\":{\"command\":\"npm test\",\"run_in_background\":true}}]}}");
                wr("{\"type\":\"system\",\"subtype\":\"task_started\",\"task_id\":\"bg1\",\"tool_use_id\":\"tu_bg\",\"description\":\"Run the full test suite\",\"task_type\":\"local_bash\",\"is_backgrounded\":true}");
                wr("{\"type\":\"system\",\"subtype\":\"task_started\",\"task_id\":\"amb\",\"description\":\"Claude Code's own housekeeping\",\"ambient\":true}");
                wr("{\"type\":\"system\",\"subtype\":\"background_tasks_changed\",\"tasks\":[{\"task_id\":\"bg1\",\"task_type\":\"local_bash\",\"description\":\"Run the full test suite\"}]}");
                wr("{\"type\":\"user\",\"message\":{\"content\":[{\"type\":\"tool_result\",\"tool_use_id\":\"tu_bg\",\"content\":\"Command running in background with ID: bg1.\"}]}}");
                InterlockedExchange(&g_bg_stop, 0), CreateThread(NULL, 0, bg_task, NULL, 0, NULL);
            }
            if (getenv("FAKE_REFUSED")) {   /* what was refused or switched (roadmap 43): auto mode refuses a step; a model switch; a warning; FAKE_REFUSED=lost: its writes lost too */
                wr("{\"type\":\"assistant\",\"message\":{\"content\":[{\"type\":\"tool_use\",\"id\":\"tu_rm\",\"name\":\"Bash\",\"input\":{\"command\":\"rm -rf ../shared\"}}]}}");
                wr("{\"type\":\"system\",\"subtype\":\"permission_denied\",\"tool_name\":\"Bash\",\"tool_use_id\":\"tu_rm\",\"decision_reason_type\":\"classifier\",\"decision_reason\":\"It deletes a folder outside the project\",\"message\":\"Permission denied\"}");
                wr("{\"type\":\"user\",\"message\":{\"content\":[{\"type\":\"tool_result\",\"tool_use_id\":\"tu_rm\",\"content\":\"Permission denied\",\"is_error\":true}]}}");
                wr("{\"type\":\"system\",\"subtype\":\"model_refusal_fallback\",\"trigger\":\"refusal\",\"direction\":\"retry\",\"original_model\":\"claude-opus-5-5\",\"fallback_model\":\"claude-sonnet-5-5\",\"request_id\":null,\"content\":\"x\"}");
                wr("{\"type\":\"system\",\"subtype\":\"informational\",\"content\":\"Effort lowered to high: your admin caps it\",\"level\":\"warning\"}");
                if (!strcmp(getenv("FAKE_REFUSED"), "lost")) wr("{\"type\":\"system\",\"subtype\":\"session_writes_lost\",\"error_code\":\"ENOSPC\",\"lost\":[\"transcript\"]}");
            }
            if (getenv("FAKE_RETRY")) {   /* it retries an API error (roadmap 42), for FAKE_RETRY ms, before going on */
                wr("{\"type\":\"system\",\"subtype\":\"api_retry\",\"attempt\":2,\"max_retries\":10,\"retry_delay_ms\":8000,\"error_status\":529,\"error\":\"overloaded\",\"uuid\":\"r\",\"session_id\":\"s\"}");
                Sleep((DWORD)atoi(getenv("FAKE_RETRY")));
            }
            if (strstr(g_last_text, "slow tests in front")) {   /* a command in the foreground (roadmap 95), as Claude Code 2.1.336 says it; the turn waits on it, until it's sent to the background */
                wr("{\"type\":\"assistant\",\"message\":{\"content\":[{\"type\":\"tool_use\",\"id\":\"tu_fg\",\"name\":\"Bash\",\"input\":{\"command\":\"npm run test:slow\",\"description\":\"Run the slow tests\"}}]}}");
                InterlockedExchange(&g_fg_bg, 0); InterlockedExchange(&g_fg_on, 1);
                wr("{\"type\":\"system\",\"subtype\":\"task_started\",\"task_id\":\"bgf\",\"tool_use_id\":\"tu_fg\",\"description\":\"Run the slow tests\",\"task_type\":\"local_bash\",\"is_backgrounded\":false}");
                int w = 0;
                for (; w < 30000 && !g_fg_bg; w += 100) Sleep(100);
                if (g_fg_bg) {
                    wr("{\"type\":\"user\",\"message\":{\"content\":[{\"type\":\"tool_result\",\"tool_use_id\":\"tu_fg\",\"content\":\"Command was manually backgrounded by user with ID: bgf. Output is being written to: /tmp/claude/tasks/bgf.output\"}]}}");
                    wr("{\"type\":\"assistant\",\"message\":{\"content\":[{\"type\":\"text\",\"text\":\"The slow tests go on in the background; I'll go on meanwhile.\"}]}}");
                    CreateThread(NULL, 0, fg_task, NULL, 0, NULL);
                } else {
                    wr("{\"type\":\"system\",\"subtype\":\"task_notification\",\"task_id\":\"bgf\",\"tool_use_id\":\"tu_fg\",\"status\":\"completed\",\"output_file\":\"\",\"summary\":\"done\"}");
                    wr("{\"type\":\"user\",\"message\":{\"content\":[{\"type\":\"tool_result\",\"tool_use_id\":\"tu_fg\",\"content\":\"all passed\"}]}}");
                }
                InterlockedExchange(&g_fg_on, 0);
            }
            if (strstr(g_last_text, "commit and push")) {   /* it commits and pushes (roadmap 91), as Claude Code 2.1.334 says it: the signal as each git command ends, then the tool's result with what it did */
                wr("{\"type\":\"assistant\",\"message\":{\"content\":[{\"type\":\"tool_use\",\"id\":\"tu_git\",\"name\":\"Bash\",\"input\":{\"command\":\"git commit -am 'add b' && git push origin main\",\"description\":\"Commit and push\"}}]}}");
                wr("{\"type\":\"system\",\"subtype\":\"vcs_state_changed\",\"kind\":\"commit\",\"branch\":\"main\",\"cwd\":\"C:\\\\proj\",\"uuid\":\"v1\",\"session_id\":\"s\"}");
                wr("{\"type\":\"system\",\"subtype\":\"vcs_state_changed\",\"kind\":\"push\",\"branch\":\"main\",\"cwd\":\"C:\\\\proj\",\"uuid\":\"v2\",\"session_id\":\"s\"}");
                wr("{\"type\":\"user\",\"message\":{\"role\":\"user\",\"content\":[{\"tool_use_id\":\"tu_git\",\"type\":\"tool_result\",\"content\":\"[main fc86089] add b\\nTo origin\\n   de990da..fc86089  main -> main\",\"is_error\":false}]},\"tool_use_result\":{\"stdout\":\"[main fc86089] add b\",\"stderr\":\"\",\"interrupted\":false,\"gitOperation\":{\"commit\":{\"sha\":\"fc86089\",\"kind\":\"committed\",\"branch\":\"main\"},\"push\":{\"branch\":\"main\"}}}}");
            }
            if (getenv("FAKE_FAIL_MODEL")) {   /* its model fails (roadmap 90), as Claude Code 2.1.334 says it: with --fallback-model, switched for this turn; without, the turn ends */
                const char *cl = GetCommandLineA(), *mp = strstr(cl, "--model "), *fp = strstr(cl, "--fallback-model ");
                char mdl[96] = "", fb[96] = "";
                if (mp) sscanf(mp + 8, "%95s", mdl);
                if (fp) sscanf(fp + 17, "%95s", fb);
                if (mdl[0] && !strcmp(mdl, getenv("FAKE_FAIL_MODEL"))) {
                    char fl[700];
                    if (fb[0]) {
                        snprintf(fl, sizeof fl, "{\"type\":\"system\",\"subtype\":\"model_fallback\",\"uuid\":\"mf-%d\",\"trigger\":\"model_not_found\",\"original_model\":\"%s\",\"fallback_model\":\"%s\",\"content\":\"Switched to %s because %s is not available\",\"session_id\":\"s\"}", n, mdl, fb, fb, mdl);
                        wr(fl);
                    } else {
                        snprintf(fl, sizeof fl, "{\"type\":\"assistant\",\"message\":{\"model\":\"<synthetic>\",\"content\":[{\"type\":\"text\",\"text\":\"There's an issue with the selected model (%s). It may not exist or you may not have access to it.\"}]}}", mdl);
                        wr(fl);
                        snprintf(fl, sizeof fl, "{\"type\":\"result\",\"subtype\":\"success\",\"is_error\":true,\"result\":\"There's an issue with the selected model (%s). It may not exist or you may not have access to it.\",\"total_cost_usd\":0,\"duration_ms\":300,\"session_id\":\"s\"}", mdl);
                        wr(fl);
                        continue;
                    }
                }
            }
            if (getenv("FAKE_LIMIT")) {   /* a usage limit (roadmap 42): "warning" (86% of the 5-hour limit), or "reached" (the weekly one) */
                char rl[400];
                int reached = !strcmp(getenv("FAKE_LIMIT"), "reached");
                static long long t0;   /* a window's reset is fixed, as Claude Code's is: not a new one each turn */
                if (!t0) t0 = (long long)time(NULL);
                snprintf(rl, sizeof rl, "{\"type\":\"rate_limit_event\",\"rate_limit_info\":{\"status\":\"%s\",\"rateLimitType\":\"%s\",\"resetsAt\":%lld,\"utilization\":%s},\"uuid\":\"l\",\"session_id\":\"s\"}",
                         reached ? "rejected" : "allowed_warning", reached ? "seven_day" : "five_hour", t0 + (reached ? 3 * 3600 : 2 * 3600), reached ? "1.0" : "0.86");
                wr(rl);
                if (reached) {   /* and the turn ends there, as Claude Code's does */
                    wr("{\"type\":\"result\",\"subtype\":\"success\",\"is_error\":true,\"result\":\"You've hit your weekly limit.\",\"total_cost_usd\":0,\"duration_ms\":10,\"session_id\":\"s\"}");
                    continue;
                }
            }
            if (getenv("FAKE_DIE_MID_TURN")) { fprintf(stderr, "%s\n", getenv("FAKE_DIE_MID_TURN")); fflush(stderr); fflush(stdout); _exit(1); }   /* (not exit: the reader holds stdin's lock) its writes lost, say (roadmap 32) */
            int i, stopped = 0, steps = getenv("FAKE_STEPS") ? atoi(getenv("FAKE_STEPS")) : 6;
            for (i = 1; i <= steps && !stopped; i++) {
                for (int k = 0; k < 10; k++) { Sleep(100); if (interrupted) { stopped = 1; break; } }
                if (stopped) break;
                char buf[512];
                if (i == 1)
                    snprintf(buf, sizeof buf, "{\"type\":\"assistant\",\"message\":{\"usage\":{\"input_tokens\":1200,\"cache_read_input_tokens\":80000,\"cache_creation_input_tokens\":2400,\"output_tokens\":300},\"content\":[{\"type\":\"thinking\",\"thinking\":\"The user wants turn %d. I should check the project layout first, then answer briefly.\"},{\"type\":\"text\",\"text\":\"Background step %d of %d (turn %d).\"}]}}", n, i, steps, n);
                else
                    snprintf(buf, sizeof buf, "{\"type\":\"assistant\",\"message\":{\"content\":[{\"type\":\"text\",\"text\":\"Background step %d of %d (turn %d).\"}]}}", i, steps, n);
                wr(buf);
            }
            if (!stopped) {   /* a tool call on a real file, then a reply with paths and a code block */
                wr("{\"type\":\"assistant\",\"message\":{\"content\":[{\"type\":\"tool_use\",\"id\":\"tu1\",\"name\":\"Read\",\"input\":{\"file_path\":\"C:\\\\proj\\\\src\\\\app.js\"}}]}}");
                wr("{\"type\":\"user\",\"message\":{\"content\":[{\"type\":\"tool_result\",\"tool_use_id\":\"tu1\",\"content\":\"     1\\u2192const express = require('express');\\n     2\\u2192const port = 3000;\"}]}}");
                if (strstr(GetCommandLineA(), "--include-partial-messages")) {   /* stream the reply in pieces */
                    static const char *long_pieces[] = { "Here is what ", "I found ", "in the project.\\n\\n", "The server ", "reads its port ", "from `src/app.js`, ", "and the default ", "is hard-coded ", "to 3000.\\n\\n",
                        "Changes:\\n\\n", "- read `PORT` ", "from the environment\\n", "- fall back ", "to 3000\\n", "- log the port ", "on startup\\n\\n",
                        "| File | Change |\\n", "|---|---|\\n", "| `src/app.js` | ", "read PORT |\\n", "| `README.md` | ", "document it |\\n\\n",
                        "```js\\n", "const port = ", "process.env.PORT ", "|| 3000;\\n", "\\n", "app.listen(port, () => ", "console.log(port));\\n", "```\\n\\n",
                        "That's all. ", "Run `npm start` ", "to try it.", NULL };
                    static const char *pieces_short[] = { "The port ", "is set ", "in `src/app.js:2` ", "(see also ", "`README.md`, ",
                        "and `missing.txt` ", "which does not exist).", "\\n\\n| File | Line |\\n|---|---|\\n", "| `src/app.js` | 2 |\\n",
                        "\\n```js\\nconst port = ", "process.env.PORT ", "|| 3000;\\n", "app.listen(port);\\n```", NULL };
                    const char **pieces = getenv("FAKE_LONG") ? long_pieces : pieces_short;
                    wr("{\"type\":\"stream_event\",\"parent_tool_use_id\":null,\"event\":{\"type\":\"content_block_start\",\"index\":0,\"content_block\":{\"type\":\"text\",\"text\":\"\"}}}");
                    for (int pc = 0; pieces[pc] && !interrupted; pc++) {
                        char b2[512];
                        snprintf(b2, sizeof b2, "{\"type\":\"stream_event\",\"parent_tool_use_id\":null,\"event\":{\"type\":\"content_block_delta\",\"index\":0,\"delta\":{\"type\":\"text_delta\",\"text\":\"%s\"}}}", pieces[pc]);
                        wr(b2);
                        Sleep(getenv("FAKE_STREAM_MS") ? atoi(getenv("FAKE_STREAM_MS")) : 70);
                    }
                    if (interrupted) { stopped = 1; goto done_turn; }
                }
                wr("{\"type\":\"assistant\",\"message\":{\"content\":[{\"type\":\"text\",\"text\":\"The port is set in `src/app.js:2` (see also `README.md`, and `missing.txt` which does not exist).\\n\\n```js\\nconst port = process.env.PORT || 3000;\\napp.listen(port);\\n```\"}]}}");
            }
            if (!stopped && getenv("FAKE_WRITE") && in_worktree()) {   /* agent teams: a file of its own in its folder */
                char fn[64];
                snprintf(fn, sizeof fn, "work_claude_%lu.txt", my_pid());
                FILE *wf = fopen(fn, "wb");
                if (wf) { fputs("claude was here\n", wf); fclose(wf); }
            }
            if (!stopped && getenv("FAKE_DONE_AFTER")) {   /* loops: a turn counter that survives fresh sessions */
                int turns = 0;
                FILE *cf = fopen("fake_turns.txt", "r");
                if (cf) { if (fscanf(cf, "%d", &turns) != 1) turns = 0; fclose(cf); }
                turns++;
                cf = fopen("fake_turns.txt", "w");
                if (cf) { fprintf(cf, "%d", turns); fclose(cf); }
                if (turns >= atoi(getenv("FAKE_DONE_AFTER"))) {
                    const char *mk = getenv("FAKE_MARKER") ? getenv("FAKE_MARKER") : "LOOP_DONE";   /* e.g. "STAGE_DONE" */
                    char mb[600];
                    snprintf(mb, sizeof mb, "{\"type\":\"assistant\",\"message\":{\"content\":[{\"type\":\"text\",\"text\":\"Done with this part.\\n%s\"}]}}", mk);
                    wr(mb);
                }
            }
            if (!stopped && getenv("FAKE_STREAM_FILE")) {   /* raw stream-json lines, as if Claude sent them (subagents...) */
                FILE *sf = fopen(getenv("FAKE_STREAM_FILE"), "rb");
                int pause = getenv("FAKE_STREAM_PAUSE") ? atoi(getenv("FAKE_STREAM_PAUSE")) : 0;
                if (sf) {
                    static char sl[16384];
                    while (fgets(sl, sizeof sl, sf)) {
                        size_t L = strlen(sl);
                        while (L && (sl[L - 1] == '\n' || sl[L - 1] == '\r')) sl[--L] = 0;
                        if (L) { wr(sl); if (pause) Sleep(pause); }
                    }
                    fclose(sf);
                }
            }
            if (!stopped && getenv("FAKE_REPLY_FILE")) {   /* a canned reply (triage results...) */
                FILE *rf = fopen(getenv("FAKE_REPLY_FILE"), "rb");
                if (rf) {
                    static char body[16384], esc[32768], line[34000];
                    size_t n = fread(body, 1, sizeof body - 1, rf);
                    body[n] = 0;
                    fclose(rf);
                    size_t k = 0;
                    for (size_t i = 0; i < n && k < sizeof esc - 4; i++) {
                        if (body[i] == '"' || body[i] == '\\') { esc[k++] = '\\'; esc[k++] = body[i]; }
                        else if (body[i] == '\n') { esc[k++] = '\\'; esc[k++] = 'n'; }
                        else if (body[i] != '\r') esc[k++] = body[i];
                    }
                    esc[k] = 0;
                    snprintf(line, sizeof line, "{\"type\":\"assistant\",\"message\":{\"content\":[{\"type\":\"text\",\"text\":\"%s\"}]}}", esc);
                    wr(line);
                }
            }
            done_turn:
            char took[64] = "";
            if (g_steer[0]) {   /* (what it was told while it worked: answered in this turn, roadmap 61) */
                char sb[400];
                if (g_steer_uuid[0] && !g_steer_in) lifecycle(g_steer_uuid, "started");   /* (taken in, at its next step: roadmap 88) */
                snprintf(took, sizeof took, "%s", g_steer_uuid);
                g_steer_uuid[0] = 0;
                snprintf(sb, sizeof sb, "{\"type\":\"assistant\",\"message\":{\"content\":[{\"type\":\"text\",\"text\":\"Taking that into account: %s\"}]}}", g_steer);
                g_steer[0] = 0;
                wr(sb);
            }
            if (stopped) wr("{\"type\":\"result\",\"subtype\":\"error_during_execution\",\"is_error\":true,\"duration_ms\":1500}");
            else if (getenv("FAKE_CRED_EXPIRES")) {   /* when its sign-in ends (roadmap 53) */
                char rb[600];
                snprintf(rb, sizeof rb, "{\"type\":\"result\",\"subtype\":\"success\",\"is_error\":false,\"duration_ms\":6100,\"total_cost_usd\":0.0123,\"credential_expires_at\":\"%s\"}", getenv("FAKE_CRED_EXPIRES"));
                wr(rb);
            }
            else {   /* its fast state, as 2.1.334 says it in each result (roadmap 89): on when its --settings opt in, unless FAKE_FAST_REASON says why not */
                const char *why = g_fast_opt ? getenv("FAKE_FAST_REASON") : "sdk_opt_in_required";
                int on = g_fast_opt && !why;
                char rb[900], wy[80] = "";
                if (why) snprintf(wy, sizeof wy, ",\"fast_mode_disabled_reason\":\"%.40s\"", why);
                snprintf(rb, sizeof rb, "{\"type\":\"result\",\"subtype\":\"success\",\"is_error\":false,\"duration_ms\":6100,\"total_cost_usd\":0.0123,\"usage\":{\"input_tokens\":1200,\"output_tokens\":300,\"cache_read_input_tokens\":4000,\"cache_creation_input_tokens\":0,\"speed\":\"%s\"},\"modelUsage\":{\"claude-opus-5-5\":{\"costUSD\":0.0123,\"contextWindow\":200000}},\"fast_mode_state\":\"%s\"%s}", on ? "fast" : "standard", on ? "on" : "off", wy);
                wr(rb);
            }
            if (took[0]) lifecycle(took, "completed");
        }
    }
}
