/* A scripted ACP agent (protocol v1, JSON-RPC 2.0 over stdio) standing in for
 * `grok agent stdio` / `opencode acp`. Exercises: thought + message chunks, a shell tool
 * needing permission, an edit with a diff, a plan, usage with cost, cancellation,
 * session/load (with a history replay the client must hide), models, reasoning, modes.
 * Logs everything it receives to fake_acp_log.txt. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <windows.h>
#else
#include "fake_posix.h"
#endif

static CRITICAL_SECTION out_lock, q_lock;
static HANDLE q_event;
static char *q[256];
static int qh, qt;
static FILE *logf;

static void wr(const char *s) {
    EnterCriticalSection(&out_lock);
    fputs(s, stdout); fputc('\n', stdout); fflush(stdout);
    fprintf(logf, ">> %s\n", s); fflush(logf);
    LeaveCriticalSection(&out_lock);
}
static DWORD WINAPI reader(LPVOID p) {
    (void)p;
    char line[1 << 17];
    while (fgets(line, sizeof line, stdin)) {
        fprintf(logf, "<< %s", line); fflush(logf);
        EnterCriticalSection(&q_lock);
        q[qt % 256] = _strdup(line); qt++;
        LeaveCriticalSection(&q_lock);
        SetEvent(q_event);
    }
    ExitProcess(0);
}
static char *pop(DWORD ms) {   /* next line, or NULL after ms */
    for (;;) {
        EnterCriticalSection(&q_lock);
        if (qh < qt) { char *l = q[qh % 256]; qh++; LeaveCriticalSection(&q_lock); return l; }
        LeaveCriticalSection(&q_lock);
        if (WaitForSingleObject(q_event, ms) == WAIT_TIMEOUT) return NULL;
    }
}
static int get_id(const char *l) { const char *p = strstr(l, "\"id\":"); return p ? atoi(p + 5) : -1; }
static int cancelled;
static int cursor_mode;   /* launched as cursor-agent: Cursor's auth step, modes and extension methods */
/* wait for the response to one of our requests (by its string id); returns the line (caller frees) */
static char *await_reply(const char *id) {
    char key[64];
    snprintf(key, sizeof key, "\"%s\"", id);
    for (;;) {
        char *l = pop(60000);
        if (!l) return NULL;
        if (strstr(l, "session/cancel")) { cancelled = 1; free(l); return NULL; }
        if (strstr(l, key)) return l;
        free(l);
    }
}
/* let time pass while noticing a session/cancel */
static void pause_ms(int ms) {
    DWORD end = GetTickCount() + ms;
    while (!cancelled && GetTickCount() < end) {
        char *l = pop(end - GetTickCount() > 0 ? end - GetTickCount() : 1);
        if (!l) break;
        if (strstr(l, "session/cancel")) cancelled = 1;
        free(l);
    }
}
static void upd(const char *json_update) {
    char buf[4096];
    snprintf(buf, sizeof buf, "{\"jsonrpc\":\"2.0\",\"method\":\"session/update\",\"params\":{\"sessionId\":\"acp-sess-1\",\"update\":%s}}", json_update);
    wr(buf);
}
static const char *CONFIG =
    "\"modes\":{\"currentModeId\":\"default\",\"availableModes\":[{\"id\":\"default\",\"name\":\"Default\",\"description\":\"Ask before risky actions\"},"
    "{\"id\":\"plan\",\"name\":\"Plan\",\"description\":\"Read-only planning\"},{\"id\":\"yolo\",\"name\":\"Always approve\"}]},"
    "\"configOptions\":[{\"id\":\"model\",\"name\":\"Model\",\"category\":\"model\",\"type\":\"select\",\"currentValue\":\"build-0.1\",\"options\":["
    "{\"value\":\"build-0.1\",\"name\":\"Build 0.1\",\"description\":\"Coding model\"},{\"value\":\"big-4\",\"name\":\"Big 4\",\"description\":\"Most capable\"}]},"
    "{\"id\":\"effort\",\"name\":\"Reasoning\",\"category\":\"thought_level\",\"type\":\"select\",\"currentValue\":\"medium\",\"options\":["
    "{\"value\":\"low\",\"name\":\"Low\"},{\"value\":\"medium\",\"name\":\"Medium\"},{\"value\":\"high\",\"name\":\"High\"}]}]";

static void cursor_extras(void) {   /* Cursor: a two-question questionnaire, then a plan to approve */
    wr("{\"jsonrpc\":\"2.0\",\"id\":\"q-1\",\"method\":\"cursor/ask_question\",\"params\":{\"toolCallId\":\"call_1\",\"title\":\"Need input\","
       "\"questions\":[{\"id\":\"q1\",\"prompt\":\"Which approach should I take?\",\"options\":[{\"id\":\"small\",\"label\":\"Small fix\"},{\"id\":\"refactor\",\"label\":\"Full refactor\"}],\"allowMultiple\":false},"
       "{\"id\":\"q2\",\"prompt\":\"Which areas should I touch?\",\"options\":[{\"id\":\"api\",\"label\":\"API\"},{\"id\":\"ui\",\"label\":\"UI\"},{\"id\":\"tests\",\"label\":\"Tests\"}],\"allowMultiple\":true}]}}");
    char *r = await_reply("q-1");
    free(r);
    if (cancelled) return;
    wr("{\"jsonrpc\":\"2.0\",\"id\":\"plan-1\",\"method\":\"cursor/create_plan\",\"params\":{\"toolCallId\":\"call_2\",\"name\":\"Make the port configurable\","
       "\"overview\":\"Read the port from the environment and keep 3000 as the default.\",\"plan\":\"1. Read `PORT` in `src/app.js`.\\n2. Fall back to 3000.\\n3. Document it in the README.\","
       "\"todos\":[{\"id\":\"t1\",\"content\":\"Read PORT\",\"status\":\"pending\"},{\"id\":\"t2\",\"content\":\"Fallback to 3000\",\"status\":\"pending\"},{\"id\":\"t3\",\"content\":\"Update README\",\"status\":\"pending\"}],\"isProject\":false}}");
    r = await_reply("plan-1");
    free(r);
    if (cancelled) return;
    wr("{\"jsonrpc\":\"2.0\",\"method\":\"cursor/update_todos\",\"params\":{\"toolCallId\":\"call_3\",\"merge\":false,\"todos\":[{\"id\":\"t1\",\"content\":\"Read PORT\",\"status\":\"completed\"},{\"id\":\"t2\",\"content\":\"Fallback to 3000\",\"status\":\"completed\"},{\"id\":\"t3\",\"content\":\"Update README\",\"status\":\"in_progress\"}]}}");
    wr("{\"jsonrpc\":\"2.0\",\"method\":\"cursor/task\",\"params\":{\"toolCallId\":\"call_4\",\"description\":\"Explore codebase\",\"prompt\":\"Find where the port is set\",\"subagentType\":\"explore\",\"durationMs\":4200}}");
}

static int want_plan;   /* the prompt asked "show a plan": a plan and an edit first (the engine's richer events, end to end) */

static void prompt(int id) {
    char buf[2048];
    cancelled = 0;
    if (want_plan) {
        upd("{\"sessionUpdate\":\"plan\",\"entries\":[{\"content\":\"Read app.js\",\"status\":\"completed\"},{\"content\":\"Make the port configurable\",\"status\":\"in_progress\"},{\"content\":\"Run the tests\",\"status\":\"pending\"}]}");
        upd("{\"sessionUpdate\":\"agent_message_chunk\",\"content\":{\"type\":\"text\",\"text\":\"Here is my plan.\"}}");
        snprintf(buf, sizeof buf, "{\"jsonrpc\":\"2.0\",\"id\":%d,\"result\":{\"stopReason\":\"end_turn\"}}", id);
        wr(buf);
        return;
    }
    if (cursor_mode) {
        cursor_extras();
        if (!cancelled) {
            upd("{\"sessionUpdate\":\"agent_message_chunk\",\"content\":{\"type\":\"text\",\"text\":\"Plan approved, \"}}");
            upd("{\"sessionUpdate\":\"agent_message_chunk\",\"content\":{\"type\":\"text\",\"text\":\"the port is now configurable.\"}}");
        }
        snprintf(buf, sizeof buf, "{\"jsonrpc\":\"2.0\",\"id\":%d,\"result\":{\"stopReason\":\"%s\"}}", id, cancelled ? "cancelled" : "end_turn");
        wr(buf);
        return;
    }
    upd("{\"sessionUpdate\":\"agent_thought_chunk\",\"content\":{\"type\":\"text\",\"text\":\"Looking at the project \"}}");
    upd("{\"sessionUpdate\":\"agent_thought_chunk\",\"content\":{\"type\":\"text\",\"text\":\"structure first.\"}}");
    const char *p1[] = { "I'll ", "run the ", "tests first.", NULL };
    for (int i = 0; p1[i] && !cancelled; i++) {
        snprintf(buf, sizeof buf, "{\"sessionUpdate\":\"agent_message_chunk\",\"content\":{\"type\":\"text\",\"text\":\"%s\"}}", p1[i]);
        upd(buf); pause_ms(120);
    }
    if (!cancelled) {
        upd("{\"sessionUpdate\":\"tool_call\",\"toolCallId\":\"t1\",\"title\":\"Run npm test\",\"kind\":\"execute\",\"status\":\"pending\",\"rawInput\":{\"command\":\"npm test\"}}");
        wr("{\"jsonrpc\":\"2.0\",\"id\":\"perm-1\",\"method\":\"session/request_permission\",\"params\":{\"sessionId\":\"acp-sess-1\","
           "\"toolCall\":{\"toolCallId\":\"t1\",\"title\":\"Run npm test\",\"kind\":\"execute\",\"rawInput\":{\"command\":\"npm test\"}},"
           "\"options\":[{\"optionId\":\"allow\",\"name\":\"Allow\",\"kind\":\"allow_once\"},{\"optionId\":\"always\",\"name\":\"Always allow\",\"kind\":\"allow_always\"},"
           "{\"optionId\":\"reject\",\"name\":\"Reject\",\"kind\":\"reject_once\"}]}}");
        int answered = 0, allowed = 0;
        while (!answered && !cancelled) {   /* wait for the decision (or a cancel) */
            char *l = pop(60000);
            if (!l) break;
            if (strstr(l, "\"perm-1\"")) { answered = 1; allowed = strstr(l, "\"allow\"") || strstr(l, "\"always\""); }
            if (strstr(l, "session/cancel")) cancelled = 1;
            free(l);
        }
        if (!cancelled) {
            if (allowed) upd("{\"sessionUpdate\":\"tool_call_update\",\"toolCallId\":\"t1\",\"status\":\"completed\",\"content\":[{\"type\":\"content\",\"content\":{\"type\":\"text\",\"text\":\"PASS 3 tests\\nall good\"}}]}");
            else upd("{\"sessionUpdate\":\"tool_call_update\",\"toolCallId\":\"t1\",\"status\":\"failed\",\"content\":[{\"type\":\"content\",\"content\":{\"type\":\"text\",\"text\":\"Rejected by the user\"}}]}");
            upd("{\"sessionUpdate\":\"tool_call\",\"toolCallId\":\"t2\",\"title\":\"Edit app.js\",\"kind\":\"edit\",\"status\":\"in_progress\"}");
            pause_ms(150);
            upd("{\"sessionUpdate\":\"tool_call_update\",\"toolCallId\":\"t2\",\"status\":\"completed\",\"content\":[{\"type\":\"diff\",\"path\":\"C:\\\\proj\\\\app.js\",\"oldText\":\"const port = 3000;\",\"newText\":\"const port = process.env.PORT || 3100;\"}]}");
            upd("{\"sessionUpdate\":\"plan\",\"entries\":[{\"content\":\"Run the tests\",\"priority\":\"high\",\"status\":\"completed\"},{\"content\":\"Make the port configurable\",\"priority\":\"medium\",\"status\":\"completed\"},{\"content\":\"Update the docs\",\"priority\":\"low\",\"status\":\"pending\"}]}");
            upd("{\"sessionUpdate\":\"usage_update\",\"used\":52000,\"size\":256000,\"cost\":{\"amount\":0.0123,\"currency\":\"USD\"}}");
            const char *p2[] = { "Done: ", "tests pass ", "and the port ", "is configurable.", NULL };
            for (int i = 0; p2[i] && !cancelled; i++) {
                snprintf(buf, sizeof buf, "{\"sessionUpdate\":\"agent_message_chunk\",\"content\":{\"type\":\"text\",\"text\":\"%s\"}}", p2[i]);
                upd(buf); pause_ms(120);
            }
        }
    }
    snprintf(buf, sizeof buf, "{\"jsonrpc\":\"2.0\",\"id\":%d,\"result\":{\"stopReason\":\"%s\"}}", id,
             cancelled ? "cancelled" : getenv("FAKE_STOP") ? getenv("FAKE_STOP") : "end_turn");
    wr(buf);
}

int main(void) {
    if (strstr(GetCommandLineA(), " --version")) { printf("fake-acp 1.0.0\n"); return 0; }
    InitializeCriticalSection(&out_lock);
    InitializeCriticalSection(&q_lock);
    q_event = CreateEventW(NULL, FALSE, FALSE, NULL);
    logf = fopen("fake_acp_log.txt", "a");
    fprintf(logf, "## started: %s\n", GetCommandLineA()); fflush(logf);
    cursor_mode = strstr(GetCommandLineA(), "cursor") != NULL;
    CreateThread(NULL, 0, reader, NULL, 0, NULL);
    char buf[8192];
    for (;;) {
        char *l = pop(INFINITE);
        if (!l) continue;
        int id = get_id(l);
        if (strstr(l, "\"initialize\"")) {
            snprintf(buf, sizeof buf, "{\"jsonrpc\":\"2.0\",\"id\":%d,\"result\":{\"protocolVersion\":1,\"agentCapabilities\":{\"loadSession\":true,"
                     "\"promptCapabilities\":{\"image\":true}},\"agentInfo\":{\"name\":\"fake-acp\",\"version\":\"1.0\"},\"authMethods\":%s}}", id,
                     cursor_mode ? "[{\"id\":\"cursor_login\",\"name\":\"Cursor login\"}]" : "[]");
            wr(buf);
        } else if (strstr(l, "\"authenticate\"")) {
            snprintf(buf, sizeof buf, "{\"jsonrpc\":\"2.0\",\"id\":%d,\"result\":{}}", id);
            wr(buf);
        } else if (strstr(l, "\"session/new\"") && cursor_mode) {
            snprintf(buf, sizeof buf, "{\"jsonrpc\":\"2.0\",\"id\":%d,\"result\":{\"sessionId\":\"acp-sess-1\",\"modes\":{\"currentModeId\":\"agent\",\"availableModes\":["
                     "{\"id\":\"agent\",\"name\":\"Agent\",\"description\":\"Full tool access\"},{\"id\":\"plan\",\"name\":\"Plan\",\"description\":\"Planning, read-only\"},"
                     "{\"id\":\"ask\",\"name\":\"Ask\",\"description\":\"Q&A, read-only\"}]}}}", id);
            wr(buf);
        } else if (strstr(l, "\"session/new\"")) {
            snprintf(buf, sizeof buf, "{\"jsonrpc\":\"2.0\",\"id\":%d,\"result\":{\"sessionId\":\"acp-sess-1\",%s}}", id, CONFIG);
            wr(buf);
        } else if (strstr(l, "\"session/load\"")) {   /* replays history first: the client must not show it again */
            upd("{\"sessionUpdate\":\"user_message_chunk\",\"content\":{\"type\":\"text\",\"text\":\"REPLAYED USER MESSAGE\"}}");
            upd("{\"sessionUpdate\":\"agent_message_chunk\",\"content\":{\"type\":\"text\",\"text\":\"REPLAYED AGENT TEXT SHOULD NOT APPEAR\"}}");
            snprintf(buf, sizeof buf, "{\"jsonrpc\":\"2.0\",\"id\":%d,\"result\":{%s}}", id, CONFIG);
            wr(buf);
        } else if (strstr(l, "\"session/set_config_option\"") || strstr(l, "\"session/set_mode\"")) {
            snprintf(buf, sizeof buf, "{\"jsonrpc\":\"2.0\",\"id\":%d,\"result\":{}}", id);
            wr(buf);
        } else if (strstr(l, "\"session/prompt\"")) {
            want_plan = strstr(l, "show a plan") != NULL;
            prompt(id);
        }
        free(l);
    }
}
