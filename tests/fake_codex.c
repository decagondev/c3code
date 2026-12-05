#include <time.h>
/* Scripted stand-in for `codex app-server`: speaks the JSON-RPC flow c3code uses. */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#ifdef _WIN32
#include <windows.h>
#else
#include "fake_posix.h"
#endif
#ifdef _WIN32   /* agent teams (FAKE_WRITE): in a worktree, not the planner in the project */
static int in_worktree(void) { char d[1024]; DWORD n = GetCurrentDirectoryA(sizeof d, d); return n && n < sizeof d && strstr(d, ".worktrees"); }
static unsigned long my_pid(void) { return (unsigned long)GetCurrentProcessId(); }
#else
#include <unistd.h>
static int in_worktree(void) { char d[1024]; return getcwd(d, sizeof d) && strstr(d, ".worktrees"); }
static unsigned long my_pid(void) { return (unsigned long)getpid(); }
#endif
static FILE *logf;
static char line[1 << 16];
static int rd(void) {
    if (!fgets(line, sizeof line, stdin)) return 0;
    fprintf(logf, "<< %s", line); fflush(logf); return 1;
}
static char g_thread[64];   /* the thread it last gave: its notifications name it, as Codex's do (roadmap 93) */
static void wr(const char *s0)
{
    static char o[1 << 16];
    const char *g = strstr(s0, "\"result\":{\"thread\":{\"id\":\"");
    if (g) { g += strlen("\"result\":{\"thread\":{\"id\":\""); int k = 0; while (g[k] && g[k] != '"' && k < 63) { g_thread[k] = g[k]; k++; } g_thread[k] = 0; }
    const char *s = s0;
    if (g_thread[0]) {   /* "threadId":"th_fake123" / "th_1" (the script's) -> the thread's own */
        size_t L = 0;
        for (const char *p = s0; *p && L + 80 < sizeof o; ) {
            const char *pats[] = { "\"threadId\":\"th_fake123\"", "\"threadId\":\"th_1\"" };
            int hit = -1;
            for (int q = 0; q < 2 && hit < 0; q++) if (!strncmp(p, pats[q], strlen(pats[q]))) hit = q;
            if (hit >= 0) { L += (size_t)snprintf(o + L, sizeof o - L, "\"threadId\":\"%s\"", g_thread); p += strlen(pats[hit]); }
            else o[L++] = *p++;
        }
        o[L] = 0;
        s = o;
    }
    fputs(s, stdout); fputc('\n', stdout); fflush(stdout); fprintf(logf, ">> %s\n", s); fflush(logf);
}
static int g_pdf_on = 1, g_old_on = 0;   /* its skills, on or off (roadmap 70) */
static int reqs_on(void) { if (getenv("FAKE_CODEX_REQS")) return 1; FILE *f = fopen("fake_codex_reqs.on", "rb"); if (!f) return 0; fclose(f); return 1; }   /* (roadmap 99: or a file in its folder, for one thread of several) */
static int get_id(void) { char *p = strstr(line, "\"id\":"); return p ? atoi(p + 5) : -1; }
static void side_log(void) { FILE *f = fopen("fake_codex_side.txt", "a"); if (f) { fprintf(f, "%s\n", line); fclose(f); } }
static int side_req(void)   /* a question on the side (roadmap 94), as Codex 0.173.0 does it: an ephemeral fork (FAKE_CODEX_SIDE_NEW: a thread with no turn yet can't be), the boundary put in, a turn on it, closed */
{
    static int earlier = 0, bound = 0;
    char b[1200];
    if (strstr(line, "\"thread/fork\"") && strstr(line, "\"ephemeral\":true")) {
        side_log();
        if (getenv("FAKE_CODEX_SIDE_NEW")) snprintf(b, sizeof b, "{\"id\":%d,\"error\":{\"code\":-32600,\"message\":\"no rollout found for thread id th_fake123\"}}", get_id());
        else snprintf(b, sizeof b, "{\"id\":%d,\"result\":{\"thread\":{\"ephemeral\":true,\"id\":\"th_side1\"},\"model\":\"gpt-5-codex\"}}", get_id());   /* (not "thread":{"id": first: wr would take it for the thread's) */
        wr(b);
        return 1;
    }
    if (strstr(line, "\"thread/inject_items\"")) {
        side_log();
        bound = strstr(line, "Side conversation boundary") != NULL;
        earlier = 0;
        for (const char *q = line; (q = strstr(q, "Question: ")); q++) earlier++;
        snprintf(b, sizeof b, "{\"id\":%d,\"result\":{}}", get_id()); wr(b);
        return 1;
    }
    if (strstr(line, "\"turn/start\"") && strstr(line, "\"threadId\":\"th_side1\"")) {
        side_log();
        char q[200] = "";
        const char *tx = strstr(line, "\"text\":\"");
        if (tx) { snprintf(q, sizeof q, "%.150s", tx + 8); char *e = strchr(q, '"'); if (e) *e = 0; }
        snprintf(b, sizeof b, "{\"id\":%d,\"result\":{\"turn\":{\"id\":\"tside_1\",\"status\":\"inProgress\",\"items\":[]}}}", get_id()); wr(b);
        wr("{\"method\":\"turn/started\",\"params\":{\"threadId\":\"th_side1\",\"turn\":{\"id\":\"tside_1\",\"status\":\"inProgress\",\"items\":[]}}}");
        wr("{\"method\":\"item/started\",\"params\":{\"threadId\":\"th_side1\",\"item\":{\"type\":\"commandExecution\",\"id\":\"sc1\",\"command\":\"rg --files\",\"cwd\":\"C:\\\\proj\",\"status\":\"inProgress\"}}}");
        wr("{\"method\":\"item/completed\",\"params\":{\"threadId\":\"th_side1\",\"item\":{\"type\":\"commandExecution\",\"id\":\"sc1\",\"command\":\"rg --files\",\"status\":\"completed\",\"aggregatedOutput\":\"app.js\",\"exitCode\":0}}}");
        if (getenv("FAKE_CODEX_SIDE_FAIL")) { wr("{\"method\":\"turn/completed\",\"params\":{\"threadId\":\"th_side1\",\"turn\":{\"id\":\"tside_1\",\"status\":\"failed\",\"error\":{\"message\":\"The model is overloaded\"},\"items\":[]}}}"); return 1; }
        snprintf(b, sizeof b, "{\"method\":\"item/completed\",\"params\":{\"threadId\":\"th_side1\",\"item\":{\"type\":\"agentMessage\",\"id\":\"sm1\",\"text\":\"Codex on the side: %s (%s, %d before)\"}}}", q, bound ? "apart" : "not apart", earlier); wr(b);
        wr("{\"method\":\"thread/tokenUsage/updated\",\"params\":{\"threadId\":\"th_side1\",\"turnId\":\"tside_1\",\"tokenUsage\":{\"total\":{\"totalTokens\":77777,\"inputTokens\":77000,\"cachedInputTokens\":0,\"outputTokens\":777,\"reasoningOutputTokens\":0},\"last\":{\"totalTokens\":77777,\"inputTokens\":77000,\"cachedInputTokens\":0,\"outputTokens\":777,\"reasoningOutputTokens\":0},\"modelContextWindow\":88888}}}");
        wr("{\"method\":\"turn/completed\",\"params\":{\"threadId\":\"th_side1\",\"turn\":{\"id\":\"tside_1\",\"status\":\"completed\",\"items\":[]}}}");
        return 1;
    }
    if (strstr(line, "\"thread/unsubscribe\"")) {
        side_log();
        snprintf(b, sizeof b, "{\"id\":%d,\"result\":{\"status\":\"unsubscribed\"}}", get_id()); wr(b);
        return 2;
    }
    return 0;
}
static void wait_for(const char *needle) { while (rd()) if (strstr(line, needle)) return; exit(0); }
static char g_tier[16];   /* the tier that applies (roadmap 89) */
static void tier_of(const char *l)
{
    const char *q = strstr(l, "\"serviceTier\":\"");
    if (q) { q += 15; int k = 0; char t[16]; while (*q && *q != '"' && k < 15) t[k++] = *q++; t[k] = 0;
             snprintf(g_tier, sizeof g_tier, "%s", !strcmp(t, "fast") || !strcmp(t, "priority") ? "priority" : !strcmp(t, "default") ? "default" : ""); }
    else if (!g_tier[0] && getenv("FAKE_CODEX_TIER")) snprintf(g_tier, sizeof g_tier, "%s", getenv("FAKE_CODEX_TIER"));
}
int main(int argc, char **argv) {
#ifndef _WIN32
    {   /* what it was started with: /proc/self/cmdline, NULs between the arguments */
        FILE *c = fopen("/proc/self/cmdline", "rb"), *a = fopen("fake_codex_args.txt", "a");
        if (c && a) { int ch; while ((ch = fgetc(c)) != EOF) fputc(ch ? ch : ' ', a); fputc('\n', a); }
        if (c) fclose(c);
        if (a) fclose(a);
    }
#endif
#ifdef _WIN32
    { FILE *a = fopen("fake_codex_args.txt", "a"); if (a) { fprintf(a, "%s\n", GetCommandLineA()); fclose(a); } }
    {   /* a local model's environment, as it was started with it (work/local_models) */
        static const char *const ev[] = { "ANTHROPIC_BASE_URL", "ANTHROPIC_AUTH_TOKEN", "ANTHROPIC_MODEL", "CLAUDE_CODE_DISABLE_NONESSENTIAL_TRAFFIC", "C3_LOCAL_API_KEY", "OPENAI_BASE_URL", NULL };
        FILE *ef = NULL;
        for (int k = 0; ev[k]; k++) if (getenv(ev[k])) { if (!ef) ef = fopen("fake_env.txt", "a"); if (ef) fprintf(ef, "%s=%s\n", ev[k], getenv(ev[k])); }
        if (ef) fclose(ef);
    }
#endif
#ifndef _WIN32
    {   /* (the same, natively) */
        static const char *const ev[] = { "C3_LOCAL_API_KEY", "OPENAI_BASE_URL", NULL };
        FILE *ef = NULL;
        for (int k = 0; ev[k]; k++) if (getenv(ev[k])) { if (!ef) ef = fopen("fake_env.txt", "a"); if (ef) fprintf(ef, "%s=%s\n", ev[k], getenv(ev[k])); }
        if (ef) fclose(ef);
    }
#endif
    for (int vi = 1; vi < argc; vi++) if (!strcmp(argv[vi], "--version")) { printf("fake-codex 1.0.0\n"); return 0; }
    (void)argc; (void)argv;
    logf = fopen("fake_codex_log.txt", "a");
    fprintf(stderr, "fake codex starting (this goes to the stderr log)\n");
    char buf[4096];
    wait_for("\"initialize\"");
    sprintf(buf, "{\"id\":%d,\"result\":{\"userAgent\":\"fake-codex/0.1\"}}", get_id()); wr(buf);
    wait_for("\"initialized\"");
    while (rd()) {
        if (side_req()) {   /* a question on the side, between turns (roadmap 94) */
        } else if (strstr(line, "\"model/list\"")) {
            sprintf(buf, "{\"id\":%d,\"result\":{\"data\":["
                "{\"id\":\"gpt-5.5-codex\",\"model\":\"gpt-5.5-codex\",\"displayName\":\"GPT-5.5 Codex\",\"description\":\"Best for agentic coding\",\"hidden\":false,\"isDefault\":true,\"defaultReasoningEffort\":\"medium\",\"availableAccessPrograms\":{\"cyber\":[\"standard\",\"daybreakBlue\"]},\"serviceTiers\":[{\"id\":\"priority\",\"name\":\"Fast\",\"description\":\"1.5x speed, increased usage\"}],\"defaultServiceTier\":null,"
                "\"supportedReasoningEfforts\":[{\"reasoningEffort\":\"low\",\"description\":\"Fast responses with lighter reasoning\"},{\"reasoningEffort\":\"medium\",\"description\":\"Balanced speed and depth\"},{\"reasoningEffort\":\"high\",\"description\":\"Deeper reasoning for complex tasks\"},{\"reasoningEffort\":\"xhigh\",\"description\":\"Maximum reasoning depth\"}]},"
                "{\"id\":\"gpt-5.5-mini\",\"model\":\"gpt-5.5-mini\",\"displayName\":\"GPT-5.5 Mini\",\"description\":\"Cheaper, faster\",\"hidden\":false,\"isDefault\":false,\"defaultReasoningEffort\":\"low\",\"availableAccessPrograms\":{\"cyber\":[\"standard\"]},"
                "\"supportedReasoningEfforts\":[{\"reasoningEffort\":\"minimal\",\"description\":\"Fastest\"},{\"reasoningEffort\":\"low\",\"description\":\"Light reasoning\"}]},"
                "{\"id\":\"gpt-daybreak-blue-latest\",\"model\":\"gpt-daybreak-blue-latest\",\"displayName\":\"Daybreak Blue\",\"description\":\"Cyber defense model\",\"hidden\":true,\"isDefault\":false,\"defaultReasoningEffort\":\"high\",\"availableAccessPrograms\":{\"cyber\":[\"daybreakBlue\"]},\"supportedReasoningEfforts\":[{\"reasoningEffort\":\"medium\",\"description\":\"Balanced\"},{\"reasoningEffort\":\"high\",\"description\":\"Thorough\"}]}"
                "],\"nextCursor\":null}}", get_id());
            wr(buf);
        } else if (strstr(line, "\"account/login/start\"")) {   /* signing in (roadmap 52), as 0.164.0 answers: its page, then (you, in the browser) how it went */
            if (strstr(line, "chatgptDeviceCode")) sprintf(buf, "{\"id\":%d,\"result\":{\"type\":\"chatgptDeviceCode\",\"loginId\":\"login-1\",\"verificationUrl\":\"https://auth.openai.com/codex/device\",\"userCode\":\"WXYZ-1234\"}}", get_id());
            else sprintf(buf, "{\"id\":%d,\"result\":{\"type\":\"chatgpt\",\"loginId\":\"login-1\",\"authUrl\":\"https://auth.openai.com/oauth/authorize?fake=1&redirect_uri=http%%3A%%2F%%2F127.0.0.1%%3A1455%%2Fauth%%2Fcallback\"}}", get_id());
            wr(buf);
            Sleep(getenv("FAKE_SIGNIN_MS") ? atoi(getenv("FAKE_SIGNIN_MS")) : 1500);
            if (getenv("FAKE_CODEX_SIGNIN_FAIL")) wr("{\"method\":\"account/login/completed\",\"params\":{\"loginId\":\"login-1\",\"success\":false,\"error\":\"Login was cancelled\"}}");
            else { wr("{\"method\":\"account/login/completed\",\"params\":{\"loginId\":\"login-1\",\"success\":true,\"error\":null}}"); static char acc_env[] = "FAKE_CODEX_ACCOUNT=1"; putenv(acc_env); }
        } else if (strstr(line, "\"externalAgentConfig/detect\"")) {   /* what it finds of Claude Code's (roadmap 69), as ExternalAgentConfigDetectResponse says */
            sprintf(buf, "{\"id\":%d,\"result\":{\"items\":["
                         "{\"itemType\":\"AGENTS_MD\",\"description\":\"Import CLAUDE.md into AGENTS.md\",\"cwd\":\"C:\\\\proj\",\"details\":null},"
                         "{\"itemType\":\"SKILLS\",\"description\":\"Copy skills from Claude Code\",\"cwd\":null,\"details\":{\"skills\":[{\"name\":\"lint\"},{\"name\":\"deploy\"}],\"commands\":[],\"hooks\":[],\"mcpServers\":[],\"plugins\":[],\"sessions\":[],\"subagents\":[]}},"
                         "{\"itemType\":\"MCP_SERVER_CONFIG\",\"description\":\"Add Claude Code's MCP servers\",\"cwd\":\"C:\\\\proj\",\"details\":{\"mcpServers\":[{\"name\":\"github\"}]}},"
                         "{\"itemType\":\"SESSIONS\",\"description\":\"Recent Claude Code conversations\",\"cwd\":\"C:\\\\proj\",\"details\":{\"sessions\":[{\"cwd\":\"C:\\\\proj\",\"path\":\"C:\\\\h\\\\s.jsonl\",\"title\":\"port\"}]}}],\"connectors\":[]}}", get_id());
            wr(buf);
        } else if (strstr(line, "\"externalAgentConfig/import\"")) {   /* brought over (roadmap 69): started, its progress, then how each kind ended */
            sprintf(buf, "{\"id\":%d,\"result\":{\"importId\":\"imp1\"}}", get_id()); wr(buf);
            wr("{\"method\":\"externalAgentConfig/import/progress\",\"params\":{\"importId\":\"imp1\",\"itemTypeResults\":[{\"itemType\":\"AGENTS_MD\",\"successes\":[{\"itemType\":\"AGENTS_MD\",\"target\":\"AGENTS.md\"}],\"failures\":[]}]}}");
            Sleep(300);
            if (strstr(line, "\"MCP_SERVER_CONFIG\""))
                wr("{\"method\":\"externalAgentConfig/import/completed\",\"params\":{\"importId\":\"imp1\",\"itemTypeResults\":[{\"itemType\":\"AGENTS_MD\",\"successes\":[{\"itemType\":\"AGENTS_MD\",\"target\":\"AGENTS.md\"}],\"failures\":[]},{\"itemType\":\"SKILLS\",\"successes\":[{\"itemType\":\"SKILLS\"},{\"itemType\":\"SKILLS\"}],\"failures\":[]},{\"itemType\":\"MCP_SERVER_CONFIG\",\"successes\":[],\"failures\":[{\"itemType\":\"MCP_SERVER_CONFIG\",\"failureStage\":\"write\",\"message\":\"github needs a token Codex doesn't have\"}]}]}}");
            else wr("{\"method\":\"externalAgentConfig/import/completed\",\"params\":{\"importId\":\"imp1\",\"itemTypeResults\":[{\"itemType\":\"AGENTS_MD\",\"successes\":[{\"itemType\":\"AGENTS_MD\",\"target\":\"AGENTS.md\"}],\"failures\":[]}]}}");
        } else if (strstr(line, "\"thread/revert\"")) {   /* a fork cut before a turn (roadmap 67): FAKE_REVERT_FAIL refuses, as a turn it doesn't know */
            if (getenv("FAKE_REVERT_FAIL")) sprintf(buf, "{\"id\":%d,\"error\":{\"code\":-32600,\"message\":\"no such turn in this thread\"}}", get_id());
            else sprintf(buf, "{\"id\":%d,\"result\":{\"thread\":{\"id\":\"th_fork1\",\"turns\":[]},\"itemsBackwardsCursor\":null,\"turnsBackwardsCursor\":null}}", get_id());
            wr(buf);
        } else if (strstr(line, "\"windowsSandbox/readiness\"")) {   /* its sandbox on Windows (roadmap 64): FAKE_SANDBOX=notConfigured or updateRequired; ready otherwise */
            const char *sb = getenv("FAKE_SANDBOX");
            sprintf(buf, "{\"id\":%d,\"result\":{\"status\":\"%s\"}}", get_id(), sb && *sb ? sb : "ready");
            wr(buf);
        } else if (strstr(line, "\"windowsSandbox/setupStart\"")) {   /* set up (roadmap 64): started, then how it went; FAKE_SANDBOX_SETUP_FAIL, as a declined UAC prompt */
            int el = strstr(line, "\"elevated\"") != NULL;
            sprintf(buf, "{\"id\":%d,\"result\":{\"started\":true}}", get_id());
            wr(buf);
            if (getenv("FAKE_SANDBOX_SETUP_FAIL")) sprintf(buf, "{\"method\":\"windowsSandbox/setupCompleted\",\"params\":{\"mode\":\"%s\",\"success\":false,\"error\":\"The administrator's prompt was declined\"}}", el ? "elevated" : "unelevated");
            else { sprintf(buf, "{\"method\":\"windowsSandbox/setupCompleted\",\"params\":{\"mode\":\"%s\",\"success\":true,\"error\":null}}", el ? "elevated" : "unelevated"); static char sb_env[] = "FAKE_SANDBOX=ready"; putenv(sb_env); }
            wr(buf);
        } else if (strstr(line, "\"config/read\"")) {   /* what it may do here (roadmap 65): as ConfigReadResponse says */
            sprintf(buf, "{\"id\":%d,\"result\":{\"config\":{\"approval_policy\":\"untrusted\",\"sandbox_mode\":\"workspace-write\",\"sandbox_workspace_write\":{\"writable_roots\":[\"C:\\\\out\"],\"network_access\":false,\"exclude_slash_tmp\":false,\"exclude_tmpdir_env_var\":false}},"
                         "\"origins\":{\"approval_policy\":{\"name\":{\"type\":\"user\",\"file\":\"C:\\\\Users\\\\tom\\\\.codex\\\\config.toml\",\"profile\":null},\"version\":\"1\"},"
                         "\"sandbox_mode\":{\"name\":{\"type\":\"project\",\"dotCodexFolder\":\"C:\\\\proj\\\\.codex\"},\"version\":\"1\"}},\"layers\":null}}", get_id());
            wr(buf);
        } else if (strstr(line, "\"hooks/list\"")) {   /* which hooks run (roadmap 62): as HooksListResponse says */
            sprintf(buf, "{\"id\":%d,\"result\":{\"data\":[{\"cwd\":\"C:\\\\proj\",\"hooks\":["
                         "{\"key\":\"h1\",\"eventName\":\"preToolUse\",\"matcher\":\"shell\",\"handlerType\":\"command\",\"command\":\"python lint.py\",\"source\":\"project\",\"sourcePath\":\"C:\\\\proj\\\\.codex\\\\hooks.json\",\"enabled\":true,\"trustStatus\":\"untrusted\",\"isManaged\":false,\"displayOrder\":1,\"timeoutSec\":60,\"currentHash\":\"x\"},"
                         "{\"key\":\"h2\",\"eventName\":\"stop\",\"matcher\":null,\"handlerType\":\"command\",\"command\":\"echo done\",\"source\":\"user\",\"sourcePath\":\"C:\\\\Users\\\\tom\\\\.codex\\\\hooks.json\",\"enabled\":true,\"trustStatus\":\"trusted\",\"isManaged\":false,\"displayOrder\":2,\"timeoutSec\":60,\"currentHash\":\"y\"}],"
                         "\"errors\":[{\"path\":\"C:\\\\proj\\\\.codex\\\\bad.json\",\"message\":\"expected a list of hooks\"}],\"warnings\":[]}]}}", get_id());
            wr(buf);
        } else if (strstr(line, "\"account/rateLimits/read\"")) {   /* how much of the plan is used (roadmap 58): as GetAccountRateLimitsResponse says */
            long long now = (long long)time(NULL);
            sprintf(buf, "{\"id\":%d,\"result\":{\"rateLimits\":{\"limitId\":\"codex\",\"limitName\":null,\"planType\":\"plus\",\"primary\":{\"usedPercent\":12,\"windowDurationMins\":300,\"resetsAt\":%lld},"
                         "\"secondary\":{\"usedPercent\":40,\"windowDurationMins\":10080,\"resetsAt\":%lld},\"credits\":{\"hasCredits\":false,\"unlimited\":false,\"balance\":null}},\"rateLimitsByLimitId\":null}}", get_id(), now + 65 * 60 + 20, now + 4 * 86400 + 30);
            wr(buf);
        } else if (strstr(line, "\"account/read\"")) {   /* signed in? (roadmap 51): FAKE_CODEX_SIGNED_OUT, as Codex 0.164 says a sign-in it couldn't renew */
            if (getenv("FAKE_CODEX_SIGNED_OUT")) sprintf(buf, "{\"id\":%d,\"error\":{\"code\":-32603,\"message\":\"Your access token could not be refreshed. Please log out and sign in again.\"}}", get_id());
            else if (getenv("FAKE_CODEX_ACCOUNT")) sprintf(buf, "{\"id\":%d,\"result\":{\"account\":{\"type\":\"chatgpt\",\"email\":\"me@example.com\",\"planType\":\"plus\"},\"requiresOpenaiAuth\":true}}", get_id());   /* which account (roadmap 53) */
            else sprintf(buf, "{\"id\":%d,\"result\":{\"account\":null,\"requiresOpenaiAuth\":false}}", get_id());
            wr(buf);
        } else if (strstr(line, "\"thread/goal/set\"") || strstr(line, "\"thread/goal/clear\"")) {   /* its own goal (roadmap 77), as Codex 0.172.0 does it: set active, it starts a turn by itself */
            { FILE *gf = fopen("fake_codex_goal.txt", "a"); if (gf) { fprintf(gf, "%s\n", line); fclose(gf); } }
            if (strstr(line, "\"thread/goal/clear\"")) {
                sprintf(buf, "{\"id\":%d,\"result\":{\"cleared\":true}}", get_id()); wr(buf);
                wr("{\"method\":\"thread/goal/cleared\",\"params\":{\"threadId\":\"th_fake123\"}}");
                continue;
            }
            const char *st = strstr(line, "\"status\":\"paused\"") ? "paused" : "active";
            sprintf(buf, "{\"id\":%d,\"result\":{\"goal\":{\"threadId\":\"th_fake123\",\"objective\":\"List the files here\",\"status\":\"%s\",\"tokenBudget\":100000,\"tokensUsed\":0,\"timeUsedSeconds\":0,\"createdAt\":1,\"updatedAt\":1}}}", get_id(), st); wr(buf);
            if (!strcmp(st, "paused")) continue;
            wr("{\"method\":\"turn/started\",\"params\":{\"threadId\":\"th_fake123\",\"turn\":{\"id\":\"turn_g1\",\"status\":\"inProgress\"}}}");
            for (int k = 1; k <= 3; k++) {
                sprintf(buf, "{\"method\":\"thread/goal/updated\",\"params\":{\"threadId\":\"th_fake123\",\"turnId\":\"turn_g1\",\"goal\":{\"threadId\":\"th_fake123\",\"objective\":\"List the files here\",\"status\":\"active\",\"tokenBudget\":100000,\"tokensUsed\":%d,\"timeUsedSeconds\":%d,\"createdAt\":1,\"updatedAt\":2}}}", k * 4200, k * 2);
                wr(buf);
                Sleep(1500);
            }
            wr("{\"method\":\"item/completed\",\"params\":{\"item\":{\"type\":\"agentMessage\",\"id\":\"mg\",\"text\":\"Listed the files: app.js, README.md.\"}}}");
            wr("{\"method\":\"thread/goal/updated\",\"params\":{\"threadId\":\"th_fake123\",\"turnId\":\"turn_g1\",\"goal\":{\"threadId\":\"th_fake123\",\"objective\":\"List the files here\",\"status\":\"complete\",\"tokenBudget\":100000,\"tokensUsed\":13000,\"timeUsedSeconds\":7,\"createdAt\":1,\"updatedAt\":3}}}");
            wr("{\"method\":\"turn/completed\",\"params\":{\"turn\":{\"id\":\"turn_g1\",\"status\":\"completed\",\"items\":[]}}}");
        } else if (strstr(line, "\"review/start\"")) {   /* its own review (roadmap 75), inline on the thread, as its schema says; FAKE_REVIEW_FAIL refuses */
            { FILE *rf = fopen("fake_codex_review.txt", "a"); if (rf) { fprintf(rf, "%s\n", line); fclose(rf); } }
            if (getenv("FAKE_REVIEW_FAIL")) { sprintf(buf, "{\"id\":%d,\"error\":{\"code\":-32600,\"message\":\"There are no changes to review\"}}", get_id()); wr(buf); continue; }
            sprintf(buf, "{\"id\":%d,\"result\":{\"reviewThreadId\":\"th_fake123\",\"turn\":{\"id\":\"turn_r1\",\"status\":\"inProgress\",\"items\":[]}}}", get_id()); wr(buf);
            wr("{\"method\":\"turn/started\",\"params\":{\"turn\":{\"id\":\"turn_r1\",\"status\":\"inProgress\"}}}");
            wr("{\"method\":\"item/started\",\"params\":{\"item\":{\"type\":\"enteredReviewMode\",\"id\":\"rv0\",\"review\":\"current changes\"}}}");
            wr("{\"method\":\"item/started\",\"params\":{\"item\":{\"type\":\"commandExecution\",\"id\":\"rvc\",\"command\":\"git diff\",\"cwd\":\"C:\\\\proj\",\"status\":\"inProgress\"}}}");
            Sleep(1500);
            wr("{\"method\":\"item/completed\",\"params\":{\"item\":{\"type\":\"commandExecution\",\"id\":\"rvc\",\"command\":\"git diff\",\"status\":\"completed\",\"aggregatedOutput\":\"diff\",\"exitCode\":0}}}");
            Sleep(3000);
            wr("{\"method\":\"item/completed\",\"params\":{\"item\":{\"type\":\"exitedReviewMode\",\"id\":\"rv1\",\"review\":\"- app.js:3: the port is read before the config loads (P1).\\n- No tests cover the new route.\"}}}");
            wr("{\"method\":\"turn/completed\",\"params\":{\"turn\":{\"id\":\"turn_r1\",\"status\":\"completed\",\"items\":[]}}}");
        } else if (strstr(line, "\"skills/config/write\"")) {   /* a skill turned off or on (roadmap 70): by its path; FAKE_SKILL_WRITE_FAIL refuses */
            int en = strstr(line, "\"enabled\":true") != NULL;
            if (getenv("FAKE_SKILL_WRITE_FAIL")) sprintf(buf, "{\"id\":%d,\"error\":{\"code\":-32603,\"message\":\"config.toml is read-only\"}}", get_id());
            else { if (strstr(line, "pdf-reader")) g_pdf_on = en; else g_old_on = en; sprintf(buf, "{\"id\":%d,\"result\":{\"effectiveEnabled\":%s}}", get_id(), en ? "true" : "false"); }
            wr(buf);
        } else if (strstr(line, "\"skills/list\"")) {   /* its skills (roadmap 48): FAKE_CODEX_SKILLS, one on and one off */
            if (getenv("FAKE_CODEX_SKILLS")) {
                sprintf(buf, "{\"id\":%d,\"result\":{\"data\":[{\"cwd\":\"C:\\\\proj\",\"errors\":[],\"skills\":["
                    "{\"name\":\"pdf-reader\",\"description\":\"Read and summarise PDF files\",\"path\":\"C:\\\\Users\\\\me\\\\.codex\\\\skills\\\\pdf-reader\\\\SKILL.md\",\"scope\":\"user\",\"enabled\":%s},"
                    "{\"name\":\"old-skill\",\"description\":\"Off\",\"path\":\"C:\\\\x\",\"scope\":\"user\",\"enabled\":%s}]}]}}", get_id(), g_pdf_on ? "true" : "false", g_old_on ? "true" : "false");
                if (strstr(line, "proj2")) {   /* another repository's skills too, as 0.174.0 lists each folder asked for (roadmap 100) */
                    size_t L = strlen(buf); buf[L - 3] = 0;   /* (before "]}}") */
                    strcat(buf, ",{\"cwd\":\"C:\\\\proj2\",\"errors\":[],\"skills\":[{\"name\":\"api-deploy\",\"description\":\"Deploy the API\",\"path\":\"C:\\\\proj2\\\\.agents\\\\skills\\\\api-deploy\\\\SKILL.md\",\"scope\":\"repo\",\"enabled\":true}]}]}}");
                }
            }
            else sprintf(buf, "{\"id\":%d,\"result\":{\"data\":[]}}", get_id());
            wr(buf);
        } else if (strstr(line, "\"thread/compact/start\"")) {   /* compaction: done at once */
            sprintf(buf, "{\"id\":%d,\"result\":{}}", get_id()); wr(buf);
            Sleep(300);
            wr("{\"method\":\"thread/compacted\",\"params\":{\"threadId\":\"th_fake123\",\"turnId\":\"t\"}}");
        } else if (strstr(line, "\"thread/fork\"")) {
            sprintf(buf, "{\"id\":%d,\"result\":{\"thread\":{\"id\":\"th_forked456\"},\"model\":\"gpt-5-codex\"}}", get_id()); wr(buf);
        } else if (strstr(line, "\"thread/metadata/update\"")) {
            sprintf(buf, "{\"id\":%d,\"result\":{}}", get_id()); wr(buf);
        } else if (strstr(line, "\"configRequirements/read\"")) {   /* what an organization allows (roadmap 99): FAKE_CODEX_REQS as a requirements.toml would, else none */
            if (reqs_on()) sprintf(buf, "{\"id\":%d,\"result\":{\"supportsIndependentSpeedModes\":true,\"requirements\":{\"allowedApprovalPolicies\":[\"on-request\",\"untrusted\"],\"allowedSandboxModes\":[\"read-only\",\"workspace-write\"],\"allowedLoginMethods\":[\"api\",\"chatgpt\"],\"modelProvider\":null}}}", get_id());
            else sprintf(buf, "{\"id\":%d,\"result\":{\"supportsIndependentSpeedModes\":true,\"requirements\":null}}", get_id());
            wr(buf);
        } else if (strstr(line, "\"thread/start\"") || strstr(line, "\"thread/resume\"")) {
            tier_of(line);   /* the tier that applies, as 0.173.0 answers (roadmap 89): FAKE_CODEX_TIER is the model's own default */
            char ap[24] = "on-request", sb[24] = "workspaceWrite";   /* what it runs with, as 0.174.0 answers (roadmap 99) */
            { const char *q = strstr(line, "\"approvalPolicy\":\""); if (q) sscanf(q + 18, "%23[^\"]", ap); }
            if (strstr(line, "\"sandbox\":\"read-only\"")) strcpy(sb, "readOnly"); else if (strstr(line, "\"sandbox\":\"danger-full-access\"")) strcpy(sb, "dangerFullAccess");
            int fell = reqs_on() && strstr(line, "\"thread/start\"") && (!strcmp(ap, "never") || !strcmp(sb, "dangerFullAccess"));
            if (fell) {   /* not allowed: it falls back, and says so in Rust's words, as 0.174.0 does */
                if (!strcmp(ap, "never")) wr("{\"method\":\"configWarning\",\"params\":{\"summary\":\"Configured value for `approval_policy` is disallowed by requirements; falling back to required value OnRequest. Details: invalid value for `approval_policy`: `Never` is not in the allowed set [OnRequest, UnlessTrusted] (set by C:\\\\ProgramData\\\\OpenAI\\\\Codex\\\\requirements.toml)\",\"details\":null}}");
                if (!strcmp(sb, "dangerFullAccess")) wr("{\"method\":\"configWarning\",\"params\":{\"summary\":\"Configured value for `permission_profile` is disallowed by requirements; falling back to required value Managed { file_system: Restricted { entries: [FileSystemSandboxEntry { path: Special { value: Root }, access: Read, missing_path_behavior: None }], glob_scan_max_depth: None }, network: Restricted }. Details: invalid value for `sandbox_mode`: `DangerFullAccess` is not in the allowed set [ReadOnly, WorkspaceWrite] (set by C:\\\\ProgramData\\\\OpenAI\\\\Codex\\\\requirements.toml)\",\"details\":null}}");
                strcpy(ap, "on-request"); strcpy(sb, "readOnly");
            }
            char roots[600] = "[]";   /* the other repositories its config makes writable, as 0.174.0 answers (roadmap 100) */
            { const char *q = strstr(line, "\"writable_roots\":["); if (q && !strcmp(sb, "workspaceWrite")) { q += 17; const char *e = strchr(q, ']'); if (e && e - q < 590) { memcpy(roots, q, (size_t)(e - q + 1)); roots[e - q + 1] = 0; } } }
            sprintf(buf, "{\"id\":%d,\"result\":{\"thread\":{\"id\":\"th_fake123\"},\"model\":\"gpt-5-codex\",\"serviceTier\":%s%s%s,\"approvalPolicy\":\"%s\",\"sandbox\":{\"type\":\"%s\",\"writableRoots\":%s}}}", get_id(), g_tier[0] ? "\"" : "", g_tier[0] ? g_tier : "null", g_tier[0] ? "\"" : "", ap, sb, roots); wr(buf);
            wr("{\"method\":\"thread/started\",\"params\":{\"thread\":{\"id\":\"th_fake123\"}}}");
            if (fell) wr("{\"method\":\"warning\",\"params\":{\"threadId\":\"th_fake123\",\"message\":\"Configured value for `approval_policy` is disallowed by requirements; falling back to required value OnRequest. Details: invalid value for `approval_policy`: `Never` is not in the allowed set [OnRequest, UnlessTrusted] (set by C:\\\\ProgramData\\\\OpenAI\\\\Codex\\\\requirements.toml)\"}}");
            if (getenv("FAKE_WARNINGS")) {   /* its warnings about its own setup (roadmap 63): as the schema says */
                wr("{\"method\":\"configWarning\",\"params\":{\"summary\":\"Unknown key `sandbox_mod` in config\",\"details\":\"Did you mean `sandbox_mode`?\",\"path\":\"C:\\\\Users\\\\tom\\\\.codex\\\\config.toml\",\"range\":{\"start\":{\"line\":4,\"column\":1},\"end\":{\"line\":4,\"column\":12}}}}");
                wr("{\"method\":\"windows/worldWritableWarning\",\"params\":{\"samplePaths\":[\"C:\\\\proj\\\\build\",\"C:\\\\tools\"],\"extraCount\":2,\"failedScan\":false}}");
                wr("{\"method\":\"guardianWarning\",\"params\":{\"message\":\"This thread asked to read files outside the project\",\"threadId\":\"th_fake123\"}}");
            }
        } else if (strstr(line, "\"turn/start\"")) {
            if (reqs_on()) {   /* (roadmap 99) what each turn asked; one asking what isn't allowed is refused, as 0.174.0 does */
                FILE *qf = fopen("fake_codex_reqs.txt", "a"); if (qf) { fputs(line, qf); if (!*line || line[strlen(line) - 1] != '\n') fputc('\n', qf); fclose(qf); }
                if (strstr(line, "\"approvalPolicy\":\"never\"") || strstr(line, "\"dangerFullAccess\"")) {
                    sprintf(buf, "{\"id\":%d,\"error\":{\"code\":-32600,\"message\":\"invalid thread settings override: invalid value for `sandbox_mode`: `DangerFullAccess` is not in the allowed set [ReadOnly, WorkspaceWrite] (set by C:\\\\ProgramData\\\\OpenAI\\\\Codex\\\\requirements.toml)\"}}", get_id()); wr(buf);
                    continue;
                }
            }
            static int turn = 0; turn++;
            if (strstr(line, "\"serviceTier\"")) {   /* a tier changed by a turn: said, as thread/settings/updated (roadmap 89) */
                char was[16]; snprintf(was, sizeof was, "%s", g_tier);
                tier_of(line);
                if (strcmp(was, g_tier)) { char sb[300]; snprintf(sb, sizeof sb, "{\"method\":\"thread/settings/updated\",\"params\":{\"threadId\":\"th_fake123\",\"threadSettings\":{\"model\":\"gpt-5-codex\",\"serviceTier\":\"%s\"}}}", g_tier); wr(sb); }
            }
            if (strstr(line, "\"type\":\"skill\"")) { FILE *sf = fopen("fake_codex_skills.txt", "a"); if (sf) { const char *q = strstr(line, "\"type\":\"skill\""); fprintf(sf, "%.200s\n", q); fclose(sf); } }   /* a skill sent with the turn (roadmap 48) */
            sprintf(buf, "{\"id\":%d,\"result\":{\"turn\":{\"id\":\"turn_%d\",\"status\":\"inProgress\",\"items\":[]}}}", get_id(), turn); wr(buf);
            sprintf(buf, "{\"method\":\"turn/started\",\"params\":{\"turn\":{\"id\":\"turn_%d\",\"status\":\"inProgress\"}}}", turn); wr(buf);
            if (getenv("FAKE_CODEX_SIGNED_OUT")) {   /* the turn fails with its 401 (roadmap 51) */
                sprintf(buf, "{\"method\":\"turn/completed\",\"params\":{\"turn\":{\"id\":\"turn_%d\",\"status\":\"failed\",\"error\":{\"message\":\"unexpected status 401 Unauthorized: Provided authentication token is expired. Please try signing in again. auth error code: token_expired\"}}}}", turn); wr(buf);
                continue;
            }
            if (strstr(line, "work while I ask")) {   /* a question on the side while it works (roadmap 94): the turn goes on until the side's fork is closed */
                wr("{\"method\":\"item/started\",\"params\":{\"item\":{\"type\":\"commandExecution\",\"id\":\"wk1\",\"command\":\"npm test\",\"cwd\":\"C:\\\\proj\",\"status\":\"inProgress\"}}}");
                while (rd()) if (side_req() == 2 || strstr(line, "turn/interrupt")) break;
                Sleep(1500);
                wr("{\"method\":\"item/completed\",\"params\":{\"item\":{\"type\":\"commandExecution\",\"id\":\"wk1\",\"command\":\"npm test\",\"status\":\"completed\",\"aggregatedOutput\":\"ok\",\"exitCode\":0}}}");
                wr("{\"method\":\"item/completed\",\"params\":{\"item\":{\"type\":\"agentMessage\",\"id\":\"mw\",\"text\":\"The tests pass.\"}}}");
                sprintf(buf, "{\"method\":\"turn/completed\",\"params\":{\"turn\":{\"id\":\"turn_%d\",\"status\":\"completed\",\"items\":[]}}}", turn); wr(buf);
                continue;
            }
            if (strstr(line, "work slowly")) {   /* a message while it works (roadmap 61): it waits for turn/steer, takes it (or, FAKE_CODEX_STEER_FAIL, says its turn ended), then ends */
                while (rd() && !strstr(line, "\"turn/steer\"") && !strstr(line, "turn/interrupt")) ;
                char said[200] = "";
                const char *tx = strstr(line, "\"text\":\"");
                if (tx) { snprintf(said, sizeof said, "%.150s", tx + 8); char *e = strchr(said, '"'); if (e) *e = 0; }
                if (strstr(line, "turn/steer") && getenv("FAKE_CODEX_STEER_FAIL")) {
                    sprintf(buf, "{\"method\":\"turn/completed\",\"params\":{\"turn\":{\"id\":\"turn_%d\",\"status\":\"completed\",\"items\":[]}}}", turn); wr(buf);
                    sprintf(buf, "{\"id\":%d,\"error\":{\"code\":-32600,\"message\":\"no active turn to steer\"}}", get_id()); wr(buf);
                    continue;
                }
                if (strstr(line, "turn/steer")) { sprintf(buf, "{\"id\":%d,\"result\":{\"turnId\":\"turn_%d\"}}", get_id(), turn); wr(buf); }
                snprintf(buf, sizeof buf, "{\"method\":\"item/completed\",\"params\":{\"item\":{\"type\":\"agentMessage\",\"id\":\"ms\",\"text\":\"Taking that into account: %s\"}}}", said); wr(buf);
                sprintf(buf, "{\"method\":\"turn/completed\",\"params\":{\"turn\":{\"id\":\"turn_%d\",\"status\":\"completed\",\"items\":[]}}}", turn); wr(buf);
                continue;
            }
            if (getenv("FAKE_CODEX_PLAN")) {   /* its plan as it goes (roadmap 46): three steps, then the first done */
                wr("{\"method\":\"turn/plan/updated\",\"params\":{\"threadId\":\"th_1\",\"turnId\":\"t\",\"explanation\":null,\"plan\":[{\"step\":\"Read the failing test\",\"status\":\"inProgress\"},{\"step\":\"Fix the port parsing\",\"status\":\"pending\"},{\"step\":\"Run the tests\",\"status\":\"pending\"}]}}");
                wr("{\"method\":\"turn/plan/updated\",\"params\":{\"threadId\":\"th_1\",\"turnId\":\"t\",\"explanation\":\"The test reads PORT as a string\",\"plan\":[{\"step\":\"Read the failing test\",\"status\":\"completed\"},{\"step\":\"Fix the port parsing\",\"status\":\"inProgress\"},{\"step\":\"Run the tests\",\"status\":\"pending\"}]}}");
            }
            if (getenv("FAKE_WRITE") && in_worktree()) {   /* agent teams: a file of its own in its folder, then done */
                char fn[64];
                snprintf(fn, sizeof fn, "work_codex_%lu.txt", my_pid());
                FILE *wf = fopen(fn, "wb");
                if (wf) { fputs("codex was here\n", wf); fclose(wf); }
                wr("{\"method\":\"item/completed\",\"params\":{\"item\":{\"type\":\"agentMessage\",\"id\":\"m1\",\"text\":\"Wrote my part.\"}}}");
                sprintf(buf, "{\"method\":\"turn/completed\",\"params\":{\"turn\":{\"id\":\"turn_%d\",\"status\":\"completed\",\"items\":[]}}}", turn); wr(buf);
            } else if (getenv("FAKE_CODEX_REPLY_FILE") && fopen(getenv("FAKE_CODEX_REPLY_FILE"), "rb")) {   /* a canned reply while the file's there (goals' PROGRESS lines) */
                FILE *rf = fopen(getenv("FAKE_CODEX_REPLY_FILE"), "rb");
                char txt[2000] = "", esc[4200];
                size_t n = rf ? fread(txt, 1, sizeof txt - 1, rf) : 0;
                if (rf) fclose(rf);
                txt[n] = 0;
                size_t k = 0;
                for (size_t q = 0; txt[q] && k + 3 < sizeof esc; q++) { if (txt[q] == '\n') { esc[k++] = '\\'; esc[k++] = 'n'; } else if (txt[q] == '"' || txt[q] == '\\') { esc[k++] = '\\'; esc[k++] = txt[q]; } else if (txt[q] != '\r') esc[k++] = txt[q]; }
                esc[k] = 0;
                static char big[4600];
                snprintf(big, sizeof big, "{\"method\":\"item/completed\",\"params\":{\"item\":{\"type\":\"agentMessage\",\"id\":\"m1\",\"text\":\"%s\"}}}", esc);
                wr(big);
                sprintf(buf, "{\"method\":\"turn/completed\",\"params\":{\"turn\":{\"id\":\"turn_%d\",\"status\":\"completed\",\"items\":[]}}}", turn); wr(buf);
            } else if (strstr(line, "Rewrite the request below")) {   /* the plain-language mode's tightening helper: the request, rewritten */
                wr("{\"method\":\"item/completed\",\"params\":{\"item\":{\"type\":\"agentMessage\",\"id\":\"m1\",\"text\":\"Find where the project sets the port.\"}}}");
                sprintf(buf, "{\"method\":\"turn/completed\",\"params\":{\"turn\":{\"id\":\"turn_%d\",\"status\":\"completed\",\"items\":[]}}}", turn); wr(buf);
            } else if (strstr(line, "search the issues")) {   /* what Codex says while it works (roadmap 74): an MCP tool's progress, then the reply held for a safety check */
                wr("{\"method\":\"item/started\",\"params\":{\"item\":{\"type\":\"mcpToolCall\",\"id\":\"mc7\",\"server\":\"github\",\"tool\":\"search_issues\",\"status\":\"inProgress\",\"arguments\":{}}}}");
                for (int k = 1; k <= 3; k++) {
                    sprintf(buf, "{\"method\":\"item/mcpToolCall/progress\",\"params\":{\"threadId\":\"th_fake123\",\"turnId\":\"t\",\"itemId\":\"mc7\",\"message\":\"Fetched %d of 120 issues\"}}", k * 40);
                    wr(buf);
                    Sleep(1500);
                }
                wr("{\"method\":\"item/completed\",\"params\":{\"item\":{\"type\":\"mcpToolCall\",\"id\":\"mc7\",\"server\":\"github\",\"tool\":\"search_issues\",\"status\":\"completed\"}}}");
                wr("{\"method\":\"model/safetyBuffering/updated\",\"params\":{\"threadId\":\"th_fake123\",\"turnId\":\"t\",\"model\":\"gpt-6.2-sol\",\"reasons\":[\"cyber\"],\"useCases\":[\"code\"],\"showBufferingUi\":true,\"fasterModel\":\"gpt-6.2-sol-mini\"}}");
                Sleep(4000);
                wr("{\"method\":\"item/completed\",\"params\":{\"item\":{\"type\":\"agentMessage\",\"id\":\"m1\",\"text\":\"Found 3 open issues about the login.\"}}}");
                sprintf(buf, "{\"method\":\"turn/completed\",\"params\":{\"turn\":{\"id\":\"turn_%d\",\"status\":\"completed\",\"items\":[]}}}", turn); wr(buf);
            } else if (strstr(line, "think locally")) {   /* a local model's thinking (roadmap 102): its reasoning as text, as 0.174.0 streams gpt-oss's; no summary */
                wr("{\"method\":\"item/started\",\"params\":{\"item\":{\"type\":\"reasoning\",\"id\":\"rs_9\",\"summary\":[],\"content\":[]}}}");
                wr("{\"method\":\"item/reasoning/textDelta\",\"params\":{\"threadId\":\"th_fake123\",\"turnId\":\"t\",\"itemId\":\"rs_9\",\"delta\":\"Let me look \",\"contentIndex\":0}}");
                Sleep(3000);
                wr("{\"method\":\"item/reasoning/textDelta\",\"params\":{\"threadId\":\"th_fake123\",\"turnId\":\"t\",\"itemId\":\"rs_9\",\"delta\":\"at the files first.\",\"contentIndex\":0}}");
                Sleep(3000);
                wr("{\"method\":\"item/completed\",\"params\":{\"item\":{\"type\":\"reasoning\",\"id\":\"rs_9\",\"summary\":[],\"content\":[\"Let me look at the files first.\"]}}}");
                wr("{\"method\":\"item/completed\",\"params\":{\"item\":{\"type\":\"agentMessage\",\"id\":\"m1\",\"text\":\"Looked at them.\"}}}");
                sprintf(buf, "{\"method\":\"turn/completed\",\"params\":{\"turn\":{\"id\":\"turn_%d\",\"status\":\"completed\",\"items\":[]}}}", turn); wr(buf);
            } else if (strstr(line, "think hard")) {   /* its thinking, as it goes (roadmap 73): the summary's heading as it comes, then the reasoning done */
                wr("{\"method\":\"item/started\",\"params\":{\"item\":{\"type\":\"reasoning\",\"id\":\"rs1\",\"summary\":[],\"content\":[]}}}");
                wr("{\"method\":\"item/reasoning/summaryPartAdded\",\"params\":{\"threadId\":\"th_fake123\",\"turnId\":\"t\",\"itemId\":\"rs1\",\"summaryIndex\":0}}");
                wr("{\"method\":\"item/reasoning/summaryTextDelta\",\"params\":{\"threadId\":\"th_fake123\",\"turnId\":\"t\",\"itemId\":\"rs1\",\"summaryIndex\":0,\"delta\":\"**Checking the build\"}}");
                Sleep(1500);
                wr("{\"method\":\"item/reasoning/summaryTextDelta\",\"params\":{\"threadId\":\"th_fake123\",\"turnId\":\"t\",\"itemId\":\"rs1\",\"summaryIndex\":0,\"delta\":\" script**\\n\\nThe build step fails first.\"}}");
                Sleep(5000);
                wr("{\"method\":\"item/completed\",\"params\":{\"item\":{\"type\":\"reasoning\",\"id\":\"rs1\",\"summary\":[\"**Checking the build script**\\n\\nThe build step fails first.\"],\"content\":[]}}}");
                wr("{\"method\":\"item/completed\",\"params\":{\"item\":{\"type\":\"agentMessage\",\"id\":\"m1\",\"text\":\"Thought it through.\"}}}");
                sprintf(buf, "{\"method\":\"turn/completed\",\"params\":{\"turn\":{\"id\":\"turn_%d\",\"status\":\"completed\",\"items\":[]}}}", turn); wr(buf);
            } else if (strstr(line, "run the build")) {   /* what's running now (roadmap 66): a hook, then a command whose output comes as it runs */
                wr("{\"method\":\"item/started\",\"params\":{\"item\":{\"type\":\"commandExecution\",\"id\":\"cmd9\",\"command\":\"npm run build\",\"cwd\":\"C:\\\\proj\",\"status\":\"inProgress\"}}}");
                wr("{\"method\":\"hook/started\",\"params\":{\"threadId\":\"th_fake123\",\"turnId\":\"t\",\"run\":{\"id\":\"hk1\",\"eventName\":\"preToolUse\",\"handlerType\":\"command\",\"executionMode\":\"sync\",\"scope\":\"turn\",\"sourcePath\":\"C:\\\\proj\\\\.codex\\\\hooks.json\",\"source\":\"project\",\"displayOrder\":1,\"status\":\"running\",\"statusMessage\":\"Checking the command\",\"startedAt\":1,\"entries\":[]}}}");
                Sleep(4000);
                wr("{\"method\":\"hook/completed\",\"params\":{\"threadId\":\"th_fake123\",\"turnId\":\"t\",\"run\":{\"id\":\"hk1\",\"eventName\":\"preToolUse\",\"handlerType\":\"command\",\"executionMode\":\"sync\",\"scope\":\"turn\",\"sourcePath\":\"C:\\\\proj\\\\.codex\\\\hooks.json\",\"source\":\"project\",\"displayOrder\":1,\"status\":\"completed\",\"startedAt\":1,\"entries\":[]}}}");
                for (int k = 1; k <= 6; k++) {
                    sprintf(buf, "{\"method\":\"item/commandExecution/outputDelta\",\"params\":{\"threadId\":\"th_fake123\",\"turnId\":\"t\",\"itemId\":\"cmd9\",\"delta\":\"compiling module %d of 6\\n\"}}", k);
                    wr(buf);
                    Sleep(1000);
                }
                wr("{\"method\":\"item/completed\",\"params\":{\"item\":{\"type\":\"commandExecution\",\"id\":\"cmd9\",\"command\":\"npm run build\",\"status\":\"completed\",\"aggregatedOutput\":\"built\",\"exitCode\":0}}}");
                wr("{\"method\":\"item/completed\",\"params\":{\"item\":{\"type\":\"agentMessage\",\"id\":\"m1\",\"text\":\"Built.\"}}}");
                sprintf(buf, "{\"method\":\"turn/completed\",\"params\":{\"turn\":{\"id\":\"turn_%d\",\"status\":\"completed\",\"items\":[]}}}", turn); wr(buf);
            } else if (strstr(line, "ask a subagent")) {   /* its subagents (roadmap 93), as Codex 0.173.0 sends them with multi_agent_v2 on: one that finishes, and its own thread's notifications */
                char tb[200]; snprintf(tb, sizeof tb, "%s", g_thread);
                sprintf(buf, "{\"method\":\"item/started\",\"params\":{\"threadId\":\"%s\",\"item\":{\"type\":\"subAgentActivity\",\"model\":\"gpt-5.5\",\"id\":\"call_0\",\"kind\":\"started\",\"agentThreadId\":\"th_sub1\",\"agentPath\":\"/root/check_style\"}}}", tb); wr(buf);
                sprintf(buf, "{\"method\":\"item/completed\",\"params\":{\"threadId\":\"%s\",\"item\":{\"type\":\"subAgentActivity\",\"model\":\"gpt-5.5\",\"id\":\"call_0\",\"kind\":\"started\",\"agentThreadId\":\"th_sub1\",\"agentPath\":\"/root/check_style\"}}}", tb); wr(buf);
                wr("{\"method\":\"turn/started\",\"params\":{\"threadId\":\"th_sub1\",\"turn\":{\"id\":\"tsub_1\",\"status\":\"inProgress\",\"items\":[]}}}");
                sprintf(buf, "{\"method\":\"item/started\",\"params\":{\"threadId\":\"%s\",\"item\":{\"type\":\"collabAgentToolCall\",\"id\":\"call_1\",\"tool\":\"wait\",\"status\":\"inProgress\",\"senderThreadId\":\"%s\",\"receiverThreadIds\":[]}}}", tb, tb); wr(buf);
                Sleep(6000);
                wr("{\"method\":\"item/started\",\"params\":{\"threadId\":\"th_sub1\",\"item\":{\"type\":\"commandExecution\",\"id\":\"sc1\",\"command\":\"npx eslint src\",\"status\":\"inProgress\"}}}");
                wr("{\"method\":\"item/completed\",\"params\":{\"threadId\":\"th_sub1\",\"item\":{\"type\":\"commandExecution\",\"id\":\"sc1\",\"command\":\"npx eslint src\",\"status\":\"completed\",\"exitCode\":0,\"aggregatedOutput\":\"\"}}}");
                wr("{\"method\":\"item/completed\",\"params\":{\"threadId\":\"th_sub1\",\"item\":{\"type\":\"agentMessage\",\"id\":\"sm1\",\"text\":\"Style is clean: no lint errors in src.\"}}}");
                wr("{\"method\":\"thread/tokenUsage/updated\",\"params\":{\"threadId\":\"th_sub1\",\"turnId\":\"tsub_1\",\"tokenUsage\":{\"total\":{\"totalTokens\":99999,\"inputTokens\":90000,\"cachedInputTokens\":0,\"outputTokens\":9999,\"reasoningOutputTokens\":0},\"last\":{\"totalTokens\":99999,\"inputTokens\":90000,\"cachedInputTokens\":0,\"outputTokens\":9999,\"reasoningOutputTokens\":0},\"modelContextWindow\":100000}}}");
                wr("{\"method\":\"turn/completed\",\"params\":{\"threadId\":\"th_sub1\",\"turn\":{\"id\":\"tsub_1\",\"status\":\"completed\",\"items\":[]}}}");
                sprintf(buf, "{\"method\":\"item/completed\",\"params\":{\"threadId\":\"%s\",\"item\":{\"type\":\"subAgentActivity\",\"model\":null,\"id\":\"subagent-completed-tsub_1\",\"kind\":\"completed\",\"agentThreadId\":\"th_sub1\",\"agentPath\":\"/root/check_style\"}}}", tb); wr(buf);
                sprintf(buf, "{\"method\":\"item/completed\",\"params\":{\"threadId\":\"%s\",\"item\":{\"type\":\"collabAgentToolCall\",\"id\":\"call_1\",\"tool\":\"wait\",\"status\":\"completed\",\"senderThreadId\":\"%s\",\"receiverThreadIds\":[]}}}", tb, tb); wr(buf);
                sprintf(buf, "{\"method\":\"item/completed\",\"params\":{\"threadId\":\"%s\",\"item\":{\"type\":\"agentMessage\",\"id\":\"m1\",\"text\":\"The subagent checked the style.\"}}}", tb); wr(buf);
                sprintf(buf, "{\"method\":\"turn/completed\",\"params\":{\"threadId\":\"%s\",\"turn\":{\"id\":\"turn_%d\",\"status\":\"completed\",\"items\":[]}}}", tb, turn); wr(buf);
            } else if (strstr(line, "start a slow subagent")) {   /* (roadmap 93) one that outlives the turn, until it's stopped: turn/interrupt for its thread */
                char tb[200]; snprintf(tb, sizeof tb, "%s", g_thread);
                sprintf(buf, "{\"method\":\"item/completed\",\"params\":{\"threadId\":\"%s\",\"item\":{\"type\":\"subAgentActivity\",\"model\":\"gpt-5.5\",\"id\":\"call_0\",\"kind\":\"started\",\"agentThreadId\":\"th_sub2\",\"agentPath\":\"/root/soak_test\"}}}", tb); wr(buf);
                wr("{\"method\":\"turn/started\",\"params\":{\"threadId\":\"th_sub2\",\"turn\":{\"id\":\"tsub_2\",\"status\":\"inProgress\",\"items\":[]}}}");
                wr("{\"method\":\"item/completed\",\"params\":{\"threadId\":\"th_sub2\",\"item\":{\"type\":\"agentMessage\",\"id\":\"sm2\",\"text\":\"Still soaking...\"}}}");
                sprintf(buf, "{\"method\":\"item/completed\",\"params\":{\"threadId\":\"%s\",\"item\":{\"type\":\"agentMessage\",\"id\":\"m1\",\"text\":\"A subagent is soaking the tests.\"}}}", tb); wr(buf);
                sprintf(buf, "{\"method\":\"turn/completed\",\"params\":{\"threadId\":\"%s\",\"turn\":{\"id\":\"turn_%d\",\"status\":\"completed\",\"items\":[]}}}", tb, turn); wr(buf);
                while (rd() && !(strstr(line, "turn/interrupt") && strstr(line, "th_sub2"))) ;
                FILE *sf = fopen("fake_codex_substop.txt", "a"); if (sf) { fprintf(sf, "%s", line); fclose(sf); }
                sprintf(buf, "{\"id\":%d,\"result\":{}}", get_id()); wr(buf);
                wr("{\"method\":\"turn/completed\",\"params\":{\"threadId\":\"th_sub2\",\"turn\":{\"id\":\"tsub_2\",\"status\":\"interrupted\",\"items\":[]}}}");
            } else if (strstr(line, "start the dev server") || strstr(line, "start a quick server")) {   /* (roadmap 98) a command that outlives the turn, as Codex 0.174.0 runs one with a processId: the dev server until it's stopped (thread/backgroundTerminals/terminate), the quick one ends by itself after it */
                int quick = strstr(line, "start a quick server") != NULL;
                const char *pid = quick ? "4343" : "4242", *cmd = quick ? "npm run serve -- --once" : "npm run dev";
                char tb[200]; snprintf(tb, sizeof tb, "%s", g_thread);
                sprintf(buf, "{\"method\":\"item/started\",\"params\":{\"threadId\":\"%s\",\"item\":{\"type\":\"commandExecution\",\"id\":\"call_bg%s\",\"command\":\"%s\",\"cwd\":\"C:\\\\proj\",\"processId\":\"%s\",\"source\":\"unifiedExecStartup\",\"status\":\"inProgress\",\"aggregatedOutput\":null,\"exitCode\":null}}}", tb, pid, cmd, pid); wr(buf);
                sprintf(buf, "{\"method\":\"item/completed\",\"params\":{\"threadId\":\"%s\",\"item\":{\"type\":\"agentMessage\",\"id\":\"m1\",\"text\":\"The server is running.\"}}}", tb); wr(buf);
                sprintf(buf, "{\"method\":\"turn/completed\",\"params\":{\"threadId\":\"%s\",\"turn\":{\"id\":\"turn_%d\",\"status\":\"completed\",\"items\":[]}}}", tb, turn); wr(buf);
                sprintf(buf, "{\"method\":\"item/commandExecution/outputDelta\",\"params\":{\"threadId\":\"%s\",\"turnId\":\"t\",\"itemId\":\"call_bg%s\",\"delta\":\"listening on 5173\\n\"}}", tb, pid); wr(buf);
                if (quick) {
                    Sleep(3000);
                    sprintf(buf, "{\"method\":\"item/completed\",\"params\":{\"threadId\":\"%s\",\"item\":{\"type\":\"commandExecution\",\"id\":\"call_bg4343\",\"command\":\"%s\",\"processId\":\"4343\",\"source\":\"unifiedExecStartup\",\"status\":\"completed\",\"aggregatedOutput\":\"listening on 5173\\nserved 1 request\\n\",\"exitCode\":0}}}", tb, cmd); wr(buf);
                } else {
                    while (rd() && !strstr(line, "thread/backgroundTerminals/terminate")) ;
                    FILE *sf = fopen("fake_codex_bgstop.txt", "a"); if (sf) { fprintf(sf, "%s", line); fclose(sf); }
                    sprintf(buf, "{\"id\":%d,\"result\":{\"terminated\":true}}", get_id()); wr(buf);
                    sprintf(buf, "{\"method\":\"item/completed\",\"params\":{\"threadId\":\"%s\",\"item\":{\"type\":\"commandExecution\",\"id\":\"call_bg4242\",\"command\":\"npm run dev\",\"processId\":\"4242\",\"source\":\"unifiedExecStartup\",\"status\":\"failed\",\"aggregatedOutput\":\"listening on 5173\\n\",\"exitCode\":-1}}}", tb); wr(buf);
                }
            } else if (strstr(line, "search the web")) {   /* its web searches and an image it viewed (roadmap 81), as Codex 0.172.0 sends them */
                wr("{\"method\":\"item/started\",\"params\":{\"item\":{\"type\":\"webSearch\",\"id\":\"ws_1\",\"query\":\"sqlite wal mode\",\"action\":{\"type\":\"search\",\"query\":\"sqlite wal mode\",\"queries\":null},\"results\":null}}}");
                wr("{\"method\":\"item/completed\",\"params\":{\"item\":{\"type\":\"webSearch\",\"id\":\"ws_1\",\"query\":\"sqlite wal mode\",\"action\":{\"type\":\"search\",\"query\":\"sqlite wal mode\",\"queries\":null},\"results\":null}}}");
                wr("{\"method\":\"item/started\",\"params\":{\"item\":{\"type\":\"webSearch\",\"id\":\"ws_2\",\"query\":\"https://sqlite.org/wal.html\",\"action\":{\"type\":\"openPage\",\"url\":\"https://sqlite.org/wal.html\"},\"results\":null}}}");
                wr("{\"method\":\"item/completed\",\"params\":{\"item\":{\"type\":\"webSearch\",\"id\":\"ws_2\",\"query\":\"https://sqlite.org/wal.html\",\"action\":{\"type\":\"openPage\",\"url\":\"https://sqlite.org/wal.html\"},\"results\":null}}}");
                wr("{\"method\":\"item/started\",\"params\":{\"item\":{\"type\":\"webSearch\",\"id\":\"ws_3\",\"query\":\"'checkpoint' in https://sqlite.org/wal.html\",\"action\":{\"type\":\"findInPage\",\"url\":\"https://sqlite.org/wal.html\",\"pattern\":\"checkpoint\"},\"results\":null}}}");
                wr("{\"method\":\"item/completed\",\"params\":{\"item\":{\"type\":\"webSearch\",\"id\":\"ws_3\",\"query\":\"'checkpoint' in https://sqlite.org/wal.html\",\"action\":{\"type\":\"findInPage\",\"url\":\"https://sqlite.org/wal.html\",\"pattern\":\"checkpoint\"},\"results\":null}}}");
                wr("{\"method\":\"item/started\",\"params\":{\"item\":{\"type\":\"imageView\",\"id\":\"iv_1\",\"path\":\"C:\\\\proj\\\\shot.png\"}}}");
                wr("{\"method\":\"item/completed\",\"params\":{\"item\":{\"type\":\"imageView\",\"id\":\"iv_1\",\"path\":\"C:\\\\proj\\\\shot.png\"}}}");
                wr("{\"method\":\"item/completed\",\"params\":{\"item\":{\"type\":\"agentMessage\",\"id\":\"m1\",\"text\":\"WAL mode it is; the screenshot agrees.\"}}}");
                sprintf(buf, "{\"method\":\"turn/completed\",\"params\":{\"turn\":{\"id\":\"turn_%d\",\"status\":\"completed\",\"items\":[]}}}", turn); wr(buf);
            } else if (strstr(line, "plan the db")) {   /* Codex's Plan mode (roadmap 80): a question (as Codex 0.172.0 asks it), then its plan; it says which mode the turn was in */
                int planning = strstr(line, "\"collaborationMode\":{\"mode\":\"plan\"") != NULL;
                if (!planning) {
                    wr("{\"method\":\"item/completed\",\"params\":{\"item\":{\"type\":\"agentMessage\",\"id\":\"m1\",\"text\":\"Not in Plan mode: I'd just do it.\"}}}");
                    sprintf(buf, "{\"method\":\"turn/completed\",\"params\":{\"turn\":{\"id\":\"turn_%d\",\"status\":\"completed\",\"items\":[]}}}", turn); wr(buf);
                    continue;
                }
                wr("{\"method\":\"item/tool/requestUserInput\",\"id\":\"q-1\",\"params\":{\"threadId\":\"th_fake123\",\"turnId\":\"t\",\"itemId\":\"c1\",\"questions\":[{\"id\":\"db\",\"header\":\"Database\",\"question\":\"Which database should the app use?\",\"isOther\":true,\"isSecret\":false,\"options\":[{\"label\":\"SQLite (Recommended)\",\"description\":\"One file, no server.\"},{\"label\":\"Postgres\",\"description\":\"A server; more to run.\"}]}],\"isBlocking\":true,\"autoResolutionMs\":null}}");
                wait_for("\"q-1\"");
                char pick[200] = "nothing";
                const char *pa = strstr(line, "\"db\":{\"answers\":[\"");
                if (pa) { pa += strlen("\"db\":{\"answers\":[\""); int k = 0; while (pa[k] && pa[k] != '"' && k < 150) { pick[k] = pa[k]; k++; } pick[k] = 0; }
                wr("{\"method\":\"serverRequest/resolved\",\"params\":{\"threadId\":\"th_fake123\",\"requestId\":\"q-1\"}}");
                wr("{\"method\":\"item/completed\",\"params\":{\"item\":{\"type\":\"agentMessage\",\"id\":\"m1\",\"text\":\"Here is the plan.\"}}}");
                wr("{\"method\":\"item/started\",\"params\":{\"item\":{\"type\":\"plan\",\"id\":\"p1\",\"text\":\"\"}}}");
                sprintf(buf, "{\"method\":\"item/completed\",\"params\":{\"item\":{\"type\":\"plan\",\"id\":\"p1\",\"text\":\"# Add a database\\n\\n## Summary\\nUse %s, as you chose.\\n\\n## Test Plan\\n- open, write, read\\n\"}}}", pick); wr(buf);
                sprintf(buf, "{\"method\":\"turn/completed\",\"params\":{\"turn\":{\"id\":\"turn_%d\",\"status\":\"completed\",\"items\":[]}}}", turn); wr(buf);
            } else if (strstr(line, "Implement the plan.")) {   /* ...carried out (roadmap 80): in Default mode, with the mode's sandbox */
                const char *sb = strstr(line, "\"sandboxPolicy\":{\"type\":\"");
                char sbx[40] = "unchanged";
                if (sb) { sb += strlen("\"sandboxPolicy\":{\"type\":\""); int k = 0; while (sb[k] && sb[k] != '"' && k < 38) { sbx[k] = sb[k]; k++; } sbx[k] = 0; }
                sprintf(buf, "{\"method\":\"item/completed\",\"params\":{\"item\":{\"type\":\"agentMessage\",\"id\":\"m1\",\"text\":\"Implemented, in %s mode (sandbox %s).\"}}}", strstr(line, "\"collaborationMode\":{\"mode\":\"default\"") ? "Default" : strstr(line, "\"collaborationMode\":{\"mode\":\"plan\"") ? "Plan" : "an unsaid", sbx); wr(buf);
                sprintf(buf, "{\"method\":\"turn/completed\",\"params\":{\"turn\":{\"id\":\"turn_%d\",\"status\":\"completed\",\"items\":[]}}}", turn); wr(buf);
            } else if (strstr(line, "deploy it")) {   /* an MCP tool, under Codex (roadmap 79): it asks to run it (as Codex 0.172.0 does), the server asks a question, then a second run, asked again unless the first answer kept it for the thread */
                wr("{\"method\":\"item/started\",\"params\":{\"item\":{\"type\":\"mcpToolCall\",\"id\":\"mc1\",\"server\":\"asker\",\"tool\":\"deploy\",\"status\":\"inProgress\",\"arguments\":{\"target\":\"web-1\"}}}}");
                wr("{\"method\":\"mcpServer/elicitation/request\",\"id\":\"mcp-1\",\"params\":{\"threadId\":\"th_fake123\",\"turnId\":\"t\",\"serverName\":\"asker\",\"environmentId\":null,\"mode\":\"form\",\"_meta\":{\"codex_approval_kind\":\"mcp_tool_call\",\"persist\":[\"session\",\"always\"],\"tool_name\":\"deploy\",\"tool_description\":\"deploys\",\"tool_params\":{\"target\":\"web-1\"},\"tool_params_display\":[{\"name\":\"target\",\"value\":\"web-1\",\"display_name\":\"target\"}]},\"message\":\"Allow the asker MCP server to run tool \\\"deploy\\\"?\",\"requestedSchema\":{\"type\":\"object\",\"properties\":{}}}}");
                wait_for("\"mcp-1\"");
                int kept = strstr(line, "\"persist\":\"session\"") != NULL, ok = strstr(line, "\"accept\"") != NULL;
                wr("{\"method\":\"serverRequest/resolved\",\"params\":{\"threadId\":\"th_fake123\",\"requestId\":\"mcp-1\"}}");
                if (!ok) {
                    wr("{\"method\":\"item/completed\",\"params\":{\"item\":{\"type\":\"mcpToolCall\",\"id\":\"mc1\",\"server\":\"asker\",\"tool\":\"deploy\",\"status\":\"failed\",\"error\":{\"message\":\"user rejected MCP tool call\"}}}}");
                    wr("{\"method\":\"item/completed\",\"params\":{\"item\":{\"type\":\"agentMessage\",\"id\":\"m1\",\"text\":\"You declined the deploy.\"}}}");
                    sprintf(buf, "{\"method\":\"turn/completed\",\"params\":{\"turn\":{\"id\":\"turn_%d\",\"status\":\"completed\",\"items\":[]}}}", turn); wr(buf);
                    continue;
                }
                wr("{\"method\":\"mcpServer/elicitation/request\",\"id\":\"mcp-2\",\"params\":{\"threadId\":\"th_fake123\",\"turnId\":\"t\",\"serverName\":\"asker\",\"mode\":\"form\",\"_meta\":null,\"message\":\"Which environment?\",\"requestedSchema\":{\"type\":\"object\",\"properties\":{\"env\":{\"type\":\"string\",\"title\":\"Environment\",\"enum\":[\"staging\",\"prod\"]}},\"required\":[\"env\"]}}}");
                wait_for("\"mcp-2\"");
                wr("{\"method\":\"serverRequest/resolved\",\"params\":{\"threadId\":\"th_fake123\",\"requestId\":\"mcp-2\"}}");
                wr("{\"method\":\"item/completed\",\"params\":{\"item\":{\"type\":\"mcpToolCall\",\"id\":\"mc1\",\"server\":\"asker\",\"tool\":\"deploy\",\"status\":\"completed\",\"result\":{\"content\":[{\"type\":\"text\",\"text\":\"deployed\"}]}}}}");
                wr("{\"method\":\"item/started\",\"params\":{\"item\":{\"type\":\"mcpToolCall\",\"id\":\"mc2\",\"server\":\"asker\",\"tool\":\"deploy\",\"status\":\"inProgress\",\"arguments\":{\"target\":\"web-2\"}}}}");
                if (!kept) {
                    wr("{\"method\":\"mcpServer/elicitation/request\",\"id\":\"mcp-3\",\"params\":{\"threadId\":\"th_fake123\",\"turnId\":\"t\",\"serverName\":\"asker\",\"mode\":\"form\",\"_meta\":{\"codex_approval_kind\":\"mcp_tool_call\",\"persist\":[\"session\",\"always\"],\"tool_name\":\"deploy\",\"tool_params\":{\"target\":\"web-2\"},\"tool_params_display\":[{\"name\":\"target\",\"value\":\"web-2\",\"display_name\":\"target\"}]},\"message\":\"Allow?\",\"requestedSchema\":{\"type\":\"object\",\"properties\":{}}}}");
                    wait_for("\"mcp-3\"");
                }
                wr("{\"method\":\"item/completed\",\"params\":{\"item\":{\"type\":\"mcpToolCall\",\"id\":\"mc2\",\"server\":\"asker\",\"tool\":\"deploy\",\"status\":\"completed\",\"result\":{\"content\":[{\"type\":\"text\",\"text\":\"deployed\"}]}}}}");
                wr("{\"method\":\"item/completed\",\"params\":{\"item\":{\"type\":\"agentMessage\",\"id\":\"m1\",\"text\":\"Deployed both.\"}}}");
                sprintf(buf, "{\"method\":\"turn/completed\",\"params\":{\"turn\":{\"id\":\"turn_%d\",\"status\":\"completed\",\"items\":[]}}}", turn); wr(buf);
            } else if (strstr(line, "edit the file")) {   /* an edit with its diff (the engine's richer events, end to end) */
                wr("{\"method\":\"item/started\",\"params\":{\"item\":{\"type\":\"fileChange\",\"id\":\"fc1\",\"changes\":[{\"path\":\"app.js\",\"diff\":\"@@ -1 +1 @@\\n-const port = 3000;\\n+const port = process.env.PORT || 3000;\"}]}}}");
                wr("{\"method\":\"turn/diff/updated\",\"params\":{\"threadId\":\"th_fake123\",\"turnId\":\"t\",\"diff\":\"diff --git a/app.js b/app.js\\n--- a/app.js\\n+++ b/app.js\\n@@ -1 +1,2 @@\\n-const port = 3000;\\n+const port = process.env.PORT || 3000;\\n+app.listen(port);\\n\"}}");   /* the turn's diff (roadmap 76) */
                wr("{\"method\":\"item/completed\",\"params\":{\"item\":{\"type\":\"agentMessage\",\"id\":\"m1\",\"text\":\"Edited app.js.\"}}}");
                sprintf(buf, "{\"method\":\"turn/completed\",\"params\":{\"turn\":{\"id\":\"turn_%d\",\"status\":\"completed\",\"items\":[]}}}", turn); wr(buf);
            } else if (turn == 1) {
                Sleep(600);
                wr("{\"method\":\"item/started\",\"params\":{\"item\":{\"type\":\"commandExecution\",\"id\":\"cmd1\",\"command\":\"npm test -- --runInBand\",\"cwd\":\"C:\\\\proj\",\"status\":\"inProgress\"}}}");
                wr("{\"id\":\"srv-1\",\"method\":\"item/commandExecution/requestApproval\",\"params\":{\"itemId\":\"cmd1\",\"threadId\":\"th_fake123\",\"turnId\":\"turn_1\",\"reason\":\"runs the test suite\"}}");
                while (rd() && !strstr(line, "\"srv-1\"") && !strstr(line, "turn/interrupt")) ;
                if (strstr(line, "turn/interrupt")) {
                    sprintf(buf, "{\"id\":%d,\"result\":{}}", get_id()); wr(buf);
                    wr("{\"method\":\"item/completed\",\"params\":{\"item\":{\"type\":\"commandExecution\",\"id\":\"cmd1\",\"status\":\"declined\"}}}");
                    wr("{\"method\":\"turn/completed\",\"params\":{\"turn\":{\"id\":\"turn_1\",\"status\":\"interrupted\",\"items\":[]}}}");
                    continue;
                }
                int ok = strstr(line, "accept") != NULL;
                Sleep(400);
                if (ok) wr("{\"method\":\"item/completed\",\"params\":{\"item\":{\"type\":\"commandExecution\",\"id\":\"cmd1\",\"command\":\"npm test -- --runInBand\",\"status\":\"completed\",\"exitCode\":0,\"aggregatedOutput\":\"PASS test/randomNumber.test.js\\nTests: 3 passed\\n\"}}}");
                else wr("{\"method\":\"item/completed\",\"params\":{\"item\":{\"type\":\"commandExecution\",\"id\":\"cmd1\",\"status\":\"declined\"}}}");
                wr("{\"method\":\"item/started\",\"params\":{\"item\":{\"type\":\"fileChange\",\"id\":\"fc1\",\"status\":\"inProgress\",\"changes\":[{\"path\":\"C:\\\\proj\\\\app.js\",\"kind\":\"update\",\"diff\":\"@@ -1,3 +1,3 @@\\n const express = require('express');\\n-const port = 3000;\\n+const port = process.env.PORT || 3100;\\n\"}]}}}");
                wr("{\"id\":\"srv-2\",\"method\":\"item/fileChange/requestApproval\",\"params\":{\"itemId\":\"fc1\",\"threadId\":\"th_fake123\",\"turnId\":\"turn_1\"}}");
                wait_for("\"srv-2\"");
                wr("{\"method\":\"item/completed\",\"params\":{\"item\":{\"type\":\"fileChange\",\"id\":\"fc1\",\"status\":\"completed\",\"changes\":[]}}}");
                wr("{\"method\":\"item/completed\",\"params\":{\"item\":{\"type\":\"agentMessage\",\"id\":\"m1\",\"text\":\"Tests pass and the port is now configurable.\\n\\n| File | Change |\\n|---|---|\\n| `app.js` | reads **PORT** from the environment |\\n\\n```js\\nconst port = process.env.PORT || 3100;\\napp.listen(port, () => console.log(`listening on ${port}`));\\n```\"}}}");
                wr("{\"method\":\"turn/completed\",\"params\":{\"turn\":{\"id\":\"turn_1\",\"status\":\"completed\",\"items\":[]},\"usage\":{\"totalTokens\":4321}}}");
            } else {
                Sleep(300);
                wr("{\"method\":\"item/completed\",\"params\":{\"item\":{\"type\":\"reasoning\",\"id\":\"r2\",\"summary\":[\"**Checking the config** I'll look at how the port is read before changing anything.\"],\"content\":[]}}}");
                { static const char *pc[] = { "Second ", "turn ", "works ", "too.", NULL };
                  for (int k = 0; pc[k]; k++) {
                      sprintf(buf, "{\"method\":\"item/agentMessage/delta\",\"params\":{\"threadId\":\"th_fake123\",\"turnId\":\"t\",\"itemId\":\"m2\",\"delta\":\"%s\"}}", pc[k]);
                      wr(buf); Sleep(150);
                  } }
                wr("{\"method\":\"item/completed\",\"params\":{\"item\":{\"type\":\"agentMessage\",\"id\":\"m2\",\"text\":\"Second turn works too.\"}}}");
                wr("{\"method\":\"thread/tokenUsage/updated\",\"params\":{\"threadId\":\"th_fake123\",\"turnId\":\"t\",\"tokenUsage\":{\"total\":{\"totalTokens\":23456,\"inputTokens\":20000,\"cachedInputTokens\":15000,\"outputTokens\":3456,\"reasoningOutputTokens\":900},\"last\":{\"totalTokens\":5000,\"inputTokens\":4000,\"cachedInputTokens\":3000,\"outputTokens\":1000,\"reasoningOutputTokens\":200},\"modelContextWindow\":400000}}}");
                sprintf(buf, "{\"method\":\"turn/completed\",\"params\":{\"turn\":{\"id\":\"turn_%d\",\"status\":\"completed\",\"items\":[]}}}", turn); wr(buf);
            }
        }
    }
    return 0;
}
