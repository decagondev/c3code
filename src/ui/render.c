#include "app/c3.h"
#include "work/tool_detail.h"
#include "work/onboarding.h"
#include "work/agent_health.h"

/* this file's own functions */
static const char *tool_name_for(Thread *t, const char *id);
static void render_edit_preview(const char *name, const cJSON *input);
static void render_todos(const cJSON *input);
static void render_tool_use(Thread *t, const cJSON *block);
static const char *after_line_number(const char *p);
static void render_tool_result(Thread *t, const cJSON *block);
static void render_reasoning(Thread *t, const char *text);
static void render_event(Thread *t, const cJSON *j);
static int event_kind(const cJSON *j);

/* c3code: ui/render.c. Part of the single translation unit built from src/main.c (see ARCHITECTURE.md). */

/* ---------- transcript primitives ---------- */

/* ---------- event rendering (shared by live output and replay) ---------- */

void remember_tool(Thread *t, const char *id, const char *name)
{
    if (!id || !name) return;
    strncpy(t->tools[t->tool_pos].id, id, sizeof t->tools[0].id - 1);
    strncpy(t->tools[t->tool_pos].name, name, sizeof t->tools[0].name - 1);
    t->tools[t->tool_pos].id[sizeof t->tools[0].id - 1] = 0;
    t->tools[t->tool_pos].name[sizeof t->tools[0].name - 1] = 0;
    t->tool_pos = (t->tool_pos + 1) % TOOL_RING;
}

static const char *tool_name_for(Thread *t, const char *id)
{
    if (!id) return "";
    for (int i = 0; i < TOOL_RING; i++) if (!strcmp(t->tools[i].id, id)) return t->tools[i].name;
    return "";
}

/* Append `text` as lines with an optional prefix, at most max_lines, then a "N more" note. */
static void render_edit_preview(const char *name, const cJSON *input)
{
    char *buf = NULL;
    size_t len = 0, cap = 0;
    const char *lang = "diff";
    if (!strcmp(name, "Edit")) {
        const char *o = jstr(input, "old_string"), *n = jstr(input, "new_string");
        if (o) add_lines(&buf, &len, &cap, o, '-', 20);
        if (n) add_lines(&buf, &len, &cap, n, '+', 20);
    } else if (!strcmp(name, "MultiEdit")) {
        const cJSON *edits = cJSON_GetObjectItemCaseSensitive(input, "edits"), *e;
        int k = 0;
        cJSON_ArrayForEach(e, edits) {
            if (k++ >= 4) break;
            const char *o = jstr(e, "old_string"), *n = jstr(e, "new_string");
            if (k > 1) buf_add(&buf, &len, &cap, "@@\n", 3);
            if (o) add_lines(&buf, &len, &cap, o, '-', 10);
            if (n) add_lines(&buf, &len, &cap, n, '+', 10);
        }
    } else if (!strcmp(name, "Write")) {
        const char *c = jstr(input, "content");
        if (c) add_lines(&buf, &len, &cap, c, '+', 16);
    } else if (!strcmp(name, "Bash")) {
        const char *c = jstr(input, "command");
        if (c) add_lines(&buf, &len, &cap, c, 0, 12);
        lang = "sh";
    }
    if (buf && len) render_code_block(lang, strlen(lang), buf, len, TW(160));
    free(buf);
}

static void render_todos(const cJSON *input)
{
    const cJSON *todos = cJSON_GetObjectItemCaseSensitive(input, "todos"), *td;
    cJSON_ArrayForEach(td, todos) {
        const char *content = jstr(td, "content"), *status = jstr(td, "status");
        if (!content) continue;
        BOOL done = status && !strcmp(status, "completed");
        BOOL doing = status && !strcmp(status, "in_progress");
        Style mark = ST_BODY, text = ST_BODY;
        mark.fg = done ? C_TOOL : doing ? C_ACCENT : C_DIM;
        text.size = 95;
        if (done) { text.fg = C_DIM; text.strike = TRUE; }
        if (doing) text.bold = TRUE;
        int tab = TW(160) + TW(130);
        out_para_ex(TW(160), TW(130), 0, TW(15), 1, &tab);
        out(done ? "\xE2\x98\x91" : doing ? "\xE2\x97\x90" : "\xE2\x98\x90", &mark);   /* ☑ ◐ ☐ */
        out("\t", &text);
        out(content, &text);
        out("\n", &text);
    }
}

static void render_tool_use(Thread *t, const cJSON *block)
{
    static const char *const keys[] = { "description", "file_path", "path", "pattern", "url", "query", "command", NULL };
    const char *name = jstr(block, "name");
    const cJSON *input = cJSON_GetObjectItemCaseSensitive(block, "input");
    char own[400];
    const char *detail = td_detail(name, input, keys, own, sizeof own);   /* (a tool's own detail, roadmap 82) */
    remember_tool(t, jstr(block, "id"), name);

    out_para(0, TW(70), TW(20));
    out("\xE2\x97\x8F ", &ST_TOOL_DOT);
    out(name ? name : "tool", &ST_TOOL);
    if (detail && !(name && !strcmp(name, "Bash") && detail == jstr(input, "command"))) {
        char line[512];
        first_line(detail, line, sizeof line, 300);
        out("  ", &ST_TOOL_ARG);
        Style ds = ST_TOOL_ARG;
        if (path_linkable(line, strlen(line))) ds.link = TRUE;
        out(line, &ds);
    }
    out("\n", &ST_TOOL_ARG);
    if (!name) return;
    if (!strcmp(name, "TodoWrite")) render_todos(input);
    else render_edit_preview(name, input);
}

static const char *after_line_number(const char *p)
{
    while (*p == ' ') p++;
    if (*p < '0' || *p > '9') return NULL;
    while (*p >= '0' && *p <= '9') p++;
    if (!strncmp(p, "\xE2\x86\x92", 3)) return p + 3;
    if (*p == '\t') return p + 1;
    return NULL;
}

/* One-line summary of a Claude tool result. Returns FALSE if it shouldn't be shown at all. */
BOOL tool_result_summary(Thread *t, const cJSON *block, char *summary, size_t sz, BOOL *is_error_out)
{
    const cJSON *content = cJSON_GetObjectItemCaseSensitive(block, "content");
    const char *text = NULL;
    if (cJSON_IsString(content)) text = content->valuestring;
    else if (cJSON_IsArray(content)) {
        const cJSON *c;
        cJSON_ArrayForEach(c, content) { if ((text = jstr(c, "text"))) break; }
    }
    if (!text) text = "";
    BOOL is_error = cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(block, "is_error"));
    const char *tool = tool_name_for(t, jstr(block, "tool_use_id"));
    *is_error_out = is_error;
    if (!is_error && !strcmp(tool, "TodoWrite")) return FALSE;   /* the list itself says it all */

    int lines = 0, numbered = 0;
    for (const char *p = text; *p; ) {
        const char *nl = strchr(p, '\n');
        if (nl != p && *p != '\r') lines++;
        if (after_line_number(p)) numbered++;
        if (!nl) break;
        p = nl + 1;
    }

    char line[256];
    if (!is_error && !strcmp(tool, "Read")) {
        int n = numbered ? numbered : lines;
        snprintf(summary, sz, "Read %d line%s", n, n == 1 ? "" : "s");
    } else if (!is_error && !strcmp(tool, "Glob") && strncmp(text, "No files", 8)) {
        snprintf(summary, sz, "%d file%s", lines, lines == 1 ? "" : "s");
    } else if (!is_error && (!strcmp(tool, "Edit") || !strcmp(tool, "MultiEdit"))) {
        snprintf(summary, sz, "Updated");
    } else if (!is_error && !strcmp(tool, "Write")) {
        snprintf(summary, sz, "Written");
    } else {
        const char *start = after_line_number(text);
        first_line(start ? start : text, line, sizeof line, 160);
        if (lines > 1 && !is_error)
            snprintf(summary, sz, "%s   (+%d lines)", *line ? line : "(no output)", lines - 1);
        else
            snprintf(summary, sz, "%s", *line ? line : "(no output)");
    }
    return TRUE;
}

static void render_tool_result(Thread *t, const cJSON *block)
{
    char summary[320];
    BOOL is_error;
    if (!tool_result_summary(t, block, summary, sizeof summary, &is_error)) return;
    out_para(TW(160), 0, TW(30));
    out("\xE2\x86\xB3 ", &ST_RESULT);
    out(summary, is_error ? &ST_ERR : &ST_RESULT);
    out("\n", &ST_RESULT);
}

void render_welcome(void)   /* an empty thread: where it is, the agents found, safe first tasks (work/onboarding) */
{
    static char found[PROV_COUNT][32];
    static const char *agents[PROV_COUNT + 1];
    static int looked;
    if (!looked) {   /* once: which agents' commands are here */
        int n = 0;
        for (int p = 0; p < PROV_COUNT; p++) {
            char path[1024], *b8 = wide_to_utf8(k_prov_bin[p]);
            if (b8 && pl_find_program(b8, path, sizeof path)) { snprintf(found[n], sizeof found[n], "%s", k_prov_names_a[p]); agents[n] = found[n]; n++; }
            free(b8);
        }
        agents[n] = NULL;
        looked = 1;
    }
    const char *folder = g_cur ? g_cur->folder : NULL, *base = folder ? (strrchr(folder, '\\') ? strrchr(folder, '\\') + 1 : folder) : NULL;
    char *md = welcome_markdown(agents, folder && *folder ? project_kind(folder) : "", base && *base ? base : NULL);
    out_para(0, TW(120), TW(40));
    render_markdown(md, 0);
    free(md);
}

/* Reasoning summaries (Codex) and thinking (Claude): dim, compact, optional. */
/* "14:32" today, "Mon 14:32" this week, "12 Oct 14:32" this year, else "12 Oct 2025". */
void fmt_ts(long long ts, char *out, size_t n, BOOL full)
{
    time_t tt = (time_t)ts, now = time(NULL);
    struct tm a = *localtime(&tt), b = *localtime(&now);
    if (full) strftime(out, n, "%Y-%m-%d %H:%M", &a);
    else if (a.tm_year == b.tm_year && a.tm_yday == b.tm_yday) strftime(out, n, "%H:%M", &a);
    else if (now - tt < 6 * 86400 && tt <= now) strftime(out, n, "%a %H:%M", &a);
    else if (a.tm_year == b.tm_year) strftime(out, n, "%d %b %H:%M", &a);
    else strftime(out, n, "%d %b %Y", &a);
}

/* "You  14:32" / "Claude  14:33": the name, then the time small and dim. */
static char g_ran_on[96];   /* the model a turn went on with when its own failed (roadmap 90): its result line says it */
static char g_own_err[300];   /* Claude Code's own words for an error, shown as the error (roadmap 53): its result repeats them */

void out_header(const char *who, const Style *st, long long ts)
{
    out(who, st);
    if (ts > 0) {
        char tbuf[40], line[48];
        fmt_ts(ts, tbuf, sizeof tbuf, FALSE);
        snprintf(line, sizeof line, "   %s", tbuf);
        Style ds = ST_INFO;
        ds.italic = FALSE;
        ds.size = 85;
        out(line, &ds);
    }
    out("\n", st);
}

static void render_reasoning(Thread *t, const char *text)
{
    if (!g_show_reasoning || !text || !*text) return;
    if (t->need_header) {
        out_para(0, TW(180), TW(50));
        out_header(k_prov_names_a[t->provider], &ST_AI_HDR, g_event_ts);
        t->need_header = FALSE;
    }
    Style head = ST_INFO, body = ST_INFO;
    head.italic = FALSE;
    head.bold = TRUE;
    head.size = 85;
    body.size = 90;
    out_para(TW(40), TW(60), TW(10));
    out("Thinking\n", &head);
    char buf[1604], plain[1604];
    {   /* summaries use light Markdown (**Title** …): show it as plain text */
        size_t k = 0;
        for (const char *q = text; *q && k < sizeof plain - 1; q++) {
            if (q[0] == '*' && q[1] == '*') { q++; continue; }
            plain[k++] = *q;
        }
        plain[k] = 0;
        text = plain;
    }
    size_t n = strlen(text);
    if (n > 1500) {   /* long thinking: the start is what's useful at a glance */
        size_t k = 1500;
        while (k > 0 && ((unsigned char)text[k] & 0xC0) == 0x80) k--;
        memcpy(buf, text, k);
        strcpy(buf + k, "\xE2\x80\xA6");
        text = buf;
    }
    out_para(TW(40), 0, TW(30));
    out(text, &body);
    out("\n", &body);
}

/* Render one stored or live event into the current g_output. */
static void render_event(Thread *t, const cJSON *j)
{
    const char *c3 = jstr(j, "c3");
    if (c3) {
        const char *text = jstr(j, "text");
        if (!text) text = "";
        if (!strcmp(c3, "user")) {
            t->view.after_header = FALSE;
            out_para(0, TW(220), TW(40));
            out_header("You", &ST_USER_HDR, g_event_ts);
            if (*text) {
                out_para(0, 0, TW(40));
                out(text, &ST_BODY);
                out("\n", &ST_BODY);
            }
            if (jstr(j, "context_cmd")) {
                Style lab = ST_INFO;
                out_para(0, 0, TW(20));
                out(!strncmp(jstr(j, "context_cmd"), "pasted text", 11) ? "Included " : "Included the output of ", &lab);
                Style cs = ST_CODE;
                out(jstr(j, "context_cmd"), &cs);
                out("\n", &lab);
            }
            const cJSON *im;
            cJSON_ArrayForEach(im, cJSON_GetObjectItemCaseSensitive(j, "images")) {   /* attached images: click to open */
                if (!cJSON_IsString(im)) continue;
                Style lab = ST_INFO, pth = ST_RESULT;
                lab.italic = FALSE;
                out_para(0, 0, TW(20));
                out("Image  ", &lab);
                if (path_linkable(im->valuestring, strlen(im->valuestring))) pth.link = TRUE;
                out(im->valuestring, &pth);
                out("\n", &pth);
            }
            t->need_header = TRUE;
        } else if (!strcmp(c3, "side")) {   /* a question on the side and its answer (roadmap 87a): set apart, not the conversation */
            out_para(0, TW(180), TW(50));
            out_header("On the side", &ST_AI_HDR, g_event_ts);
            out_para(0, 0, TW(30));
            out("You asked: ", &ST_INFO);
            out(jstr(j, "question") ? jstr(j, "question") : "", &ST_INFO);
            out("\n", &ST_INFO);
            if (cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(j, "failed"))) {
                out_para(0, 0, TW(40));
                out("No answer: ", &ST_INFO);
                out(text, &ST_INFO);
                out("\n", &ST_INFO);
            } else render_markdown(text, 0);
            t->need_header = TRUE;
        } else if (!strcmp(c3, "info")) {
            out_para(0, TW(60), TW(60));
            out(text, &ST_INFO);
            out("\n", &ST_INFO);
        } else if (!strcmp(c3, "text")) {            /* agent message (markdown) */
            if (!*text) return;
            if (t->need_header) {
                out_para(0, TW(180), TW(50));
                out_header(k_prov_names_a[t->provider], &ST_AI_HDR, g_event_ts);
                t->need_header = FALSE;
            } else if (t->view.after_header) {
                t->view.after_header = FALSE;
            } else {
                out_para(0, TW(60), 0);
            }
            render_markdown(text, 0);
        } else if (!strcmp(c3, "explain") || !strcmp(c3, "context") || !strcmp(c3, "hooks") || !strcmp(c3, "permissions") || !strcmp(c3, "guide") || !strcmp(c3, "plain_check") || !strcmp(c3, "plain_trial") || !strcmp(c3, "plan_review") || !strcmp(c3, "codex_plan_review") || !strcmp(c3, "command_output")) {   /* c3code's own accounts (features/explain_turn.c, context_view.c, trace_export_ui.c), and a plan to approve (roadmap 40): not the agent talking */
            out_para(0, TW(180), TW(50));
            out_header(!strcmp(c3, "explain") ? "Explanation" : !strcmp(c3, "guide") ? "Guide" : !strcmp(c3, "plain_check") ? "Plain-language check" : !strcmp(c3, "plain_trial") ? "Does plain language help?" : !strcmp(c3, "plan_review") ? "Claude's plan, for you to approve" : !strcmp(c3, "codex_plan_review") ? "Codex's plan, for you to approve" : !strcmp(c3, "command_output") ? "What the command said" : !strcmp(c3, "hooks") ? "Hooks here" : !strcmp(c3, "permissions") ? "What the agent may do here" : "Context", &ST_AI_HDR, g_event_ts);
            t->need_header = TRUE;
            render_markdown(text, 0);
        } else if (!strcmp(c3, "reasoning")) {
            render_reasoning(t, text);
        } else if (!strcmp(c3, "shell")) {            /* a "!command" you ran */
            const char *cmd = jstr(j, "cmd");
            const cJSON *ex = cJSON_GetObjectItemCaseSensitive(j, "exit"), *ms = cJSON_GetObjectItemCaseSensitive(j, "ms");
            int code = cJSON_IsNumber(ex) ? ex->valueint : 0;
            out_para(0, TW(160), TW(20));
            Style you = ST_USER_HDR;
            out("You ran\n", &you);
            render_code_block("sh", 2, cmd ? cmd : "", cmd ? strlen(cmd) : 0, 0);
            if (*text) {   /* long output: the end is what matters */
                const char *start = text;
                int lines = 0;
                for (const char *q = text + strlen(text); q > text; q--) if (q[-1] == '\n' && ++lines >= 60) { start = q; break; }
                if (start != text) {
                    out_para(0, 0, TW(10));
                    out("\xE2\x80\xA6 earlier output hidden (Copy code has all of it)\n", &ST_INFO);
                }
                render_code_block("", 0, start, strlen(start), 0);
                if (start != text && g_span_thread && g_span_thread->view.nspans) {   /* "Copy code" on it gives the whole output */
                    struct Span *sp = &g_span_thread->view.spans[g_span_thread->view.nspans - 1];
                    if (sp->kind == SPAN_CODE) { free(sp->code); sp->code = xstrdup(text); }
                }
            }
            char res[96];
            snprintf(res, sizeof res, "exit %d  \xC2\xB7  %.1fs", code, cJSON_IsNumber(ms) ? ms->valuedouble / 1000.0 : 0.0);
            out_para(TW(160), 0, TW(40));
            out("\xE2\x86\xB3 ", &ST_RESULT);
            out(res, code ? &ST_ERR : &ST_RESULT);
            out("\n", &ST_RESULT);
        } else if (!strcmp(c3, "tool")) {            /* tool call: name, detail, optional code body */
            const char *name = jstr(j, "name"), *detail = jstr(j, "detail");
            const char *body = jstr(j, "body"), *lang = jstr(j, "lang");
            out_para(0, TW(70), TW(20));
            out("\xE2\x97\x8F ", &ST_TOOL_DOT);
            out(name ? name : "tool", &ST_TOOL);
            if (detail && *detail) {
                char line[512];
                first_line(detail, line, sizeof line, 300);
                out("  ", &ST_TOOL_ARG);
                Style da = ST_TOOL_ARG;
                if (cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(j, "path")) && path_linkable(line, strlen(line))) da.link = TRUE;   /* a file it viewed: click to open (roadmap 81) */
                out(line, &da);
            }
            out("\n", &ST_TOOL_ARG);
            if (body && *body) render_code_block(lang ? lang : "", lang ? strlen(lang) : 0, body, strlen(body), TW(160));
        } else if (!strcmp(c3, "changes")) {           /* what the turn changed: click for the diff */
            out_para(0, TW(10), TW(40));
            Style ds = ST_INFO, ls = ST_RESULT;
            ds.italic = FALSE;
            out("\xE2\x86\xB3 ", &ds);
            if (cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(j, "agent"))) out(text, &ls);   /* as the agent said them (no git: no diff to open, roadmap 76a) */
            else { ls.link = TRUE; out_link_action(text, "c3:changes", &ls); }
            char names[300] = "";
            const cJSON *f;
            int shown = 0;
            cJSON_ArrayForEach(f, cJSON_GetObjectItemCaseSensitive(j, "files")) {
                const char *pth = jstr(f, "path");
                if (!pth || shown >= 4) { if (pth) shown++; continue; }
                const char *base = strrchr(pth, '/');
                size_t L = strlen(names);
                snprintf(names + L, sizeof names - L, "%s%s", L ? ", " : "   ", base ? base + 1 : pth);
                shown++;
            }
            if (shown > 4) { size_t L = strlen(names); snprintf(names + L, sizeof names - L, ", \xE2\x80\xA6"); }
            out(names, &ds);
            if (jstr(j, "ckpt")) {   /* put the files back to before this turn; or have it reviewed */
                char act[80];
                snprintf(act, sizeof act, "c3:undo:%s", jstr(j, "ckpt"));
                out("   \xC2\xB7   ", &ds);
                out_link_action("Undo", act, &ls);
                snprintf(act, sizeof act, "c3:review:%s", jstr(j, "ckpt"));
                out("   \xC2\xB7   ", &ds);
                out_link_action("Get a review", act, &ls);
            }
            out("\n", &ds);
        } else if (!strcmp(c3, "undo")) {
            out_para(0, TW(60), TW(40));
            Style us = ST_INFO, ls2 = ST_RESULT;
            us.italic = FALSE;
            out("\xE2\x86\xB6 ", &us);
            out(text, &us);
            if (jstr(j, "redo")) {
                char act[80];
                snprintf(act, sizeof act, "c3:redo:%s", jstr(j, "redo"));
                out("   ", &us);
                out_link_action("Redo", act, &ls2);
            }
            out("\n", &us);
        } else if (!strcmp(c3, "tool_body")) {         /* more output for the tool above (e.g. its diff) */
            const char *body = jstr(j, "body"), *lang = jstr(j, "lang");
            if (body && *body) render_code_block(lang ? lang : "", lang ? strlen(lang) : 0, body, strlen(body), TW(160));
        } else if (!strcmp(c3, "plan")) {              /* an agent's plan: a checklist */
            out_para(0, TW(70), TW(20));
            out("\xE2\x97\x8F ", &ST_TOOL_DOT);
            out("Plan", &ST_TOOL);
            out("\n", &ST_TOOL_ARG);
            cJSON *wrap = cJSON_CreateObject();
            cJSON_AddItemReferenceToObject(wrap, "todos", cJSON_GetObjectItemCaseSensitive((cJSON *)j, "entries"));
            render_todos(wrap);
            cJSON_Delete(wrap);
        } else if (!strcmp(c3, "tool_result")) {
            BOOL err = cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(j, "error"));
            out_para(TW(160), 0, TW(30));
            out("\xE2\x86\xB3 ", &ST_RESULT);
            out(text, err ? &ST_ERR : &ST_RESULT);
            out("\n", &ST_RESULT);
        } else if (!strcmp(c3, "done")) {
            out_para(0, TW(110), TW(60));
            out(text, &ST_FOOTER);
            out("\n", &ST_FOOTER);
        } else if (!strcmp(c3, "turn_ids")) {          /* the agent's own ids for a turn (roadmap 67a): for a rewind, not shown */
        } else if (!strcmp(c3, "error")) {
            out_para(0, TW(80), TW(60));
            out(text, &ST_ERR);
            out("\n", &ST_ERR);
        } else {
            out_para(0, 0, 0);
            out(text, &ST_RESULT);
            out("\n", &ST_RESULT);
        }
        return;
    }
    const char *type = jstr(j, "type");
    if (!type) return;
    if (!strcmp(type, "assistant")) {
        const cJSON *msg = cJSON_GetObjectItemCaseSensitive(j, "message");
        const cJSON *content = cJSON_GetObjectItemCaseSensitive(msg, "content"), *block;
        int own_error = jstr(j, "error") && jstr(msg, "model") && !strcmp(jstr(msg, "model"), "<synthetic>");   /* Claude Code's words for an error: said as the error (roadmap 53) */
        if (own_error) { const cJSON *b0 = cJSON_GetArrayItem(content, 0); snprintf(g_own_err, sizeof g_own_err, "%s", jstr(b0, "text") ? jstr(b0, "text") : ""); }
        cJSON_ArrayForEach(block, content) {
            const char *bt = jstr(block, "type");
            if (!bt) continue;
            if (!strcmp(bt, "text")) {
                if (own_error) continue;
                const char *text = jstr(block, "text");
                if (!text || !*text) continue;
                if (t->need_header) {
                    out_para(0, TW(180), TW(50));
                    out_header("Claude", &ST_AI_HDR, g_event_ts);
                    t->need_header = FALSE;
                } else if (t->view.after_header) {
                    t->view.after_header = FALSE;
                } else {
                    out_para(0, TW(60), 0);
                }
                render_markdown(text, 0);
            } else if (!strcmp(bt, "thinking")) {
                render_reasoning(t, jstr(block, "thinking"));
            } else if (!strcmp(bt, "tool_use")) {
                render_tool_use(t, block);
            }
        }
    } else if (!strcmp(type, "user")) {
        const cJSON *msg = cJSON_GetObjectItemCaseSensitive(j, "message");
        const cJSON *content = cJSON_GetObjectItemCaseSensitive(msg, "content"), *block;
        if (cJSON_IsArray(content)) {
            cJSON_ArrayForEach(block, content) {
                const char *bt = jstr(block, "type");
                if (bt && !strcmp(bt, "tool_result")) render_tool_result(t, block);
            }
        }
    } else if (!strcmp(type, "system") && jstr(j, "subtype") && !strcmp(jstr(j, "subtype"), "model_fallback")) {   /* (said as its own line: roadmap 90) */
        snprintf(g_ran_on, sizeof g_ran_on, "%s", jstr(j, "fallback_model") ? jstr(j, "fallback_model") : "");
    } else if (!strcmp(type, "result")) {
        char own[300], ran_on[120] = "";
        if (g_ran_on[0]) snprintf(ran_on, sizeof ran_on, "  \xC2\xB7  on %s", g_ran_on);
        g_ran_on[0] = 0;
        snprintf(own, sizeof own, "%s", g_own_err);
        g_own_err[0] = 0;
        const cJSON *dur = cJSON_GetObjectItemCaseSensitive(j, "duration_ms");
        const cJSON *cost = cJSON_GetObjectItemCaseSensitive(j, "total_cost_usd");
        BOOL is_error = cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(j, "is_error"));
        char uw[800];   /* what Auto mode couldn't check (roadmap 106): said plainly; an error for that alone isn't a failed turn */
        int only = 0, unchecked = as_unchecked(j, uw, sizeof uw, &only);
        if (only) is_error = FALSE;
        char buf[512];
        out_para(0, TW(110), TW(60));
        char words[1500], fix[700];
        int rf = is_error ? agent_result_failure(j, words, sizeof words, fix, sizeof fix) : 0;
        if (is_error && (rf & AR_STARTUP)) {   /* it didn't start: Claude Code's own words, and the fix (roadmap 84a) */
            char line[2300];
            snprintf(line, sizeof line, "Claude Code didn't start: %s\n", rf & AR_WORDS ? words : "it didn't say why");
            out(line, &ST_ERR);
            if (fix[0]) { snprintf(line, sizeof line, "%s\n", fix); out(line, &ST_INFO); }
        } else if (is_error) {
            const char *res = jstr(j, "result"), *sub = jstr(j, "subtype");
            if (!res && (rf & AR_WORDS)) res = words;   /* an error result's words are its errors (roadmap 84a) */
            if (res && own[0] && !strcmp(res, own)) snprintf(buf, sizeof buf, "Turn failed.\n");   /* (its words are in the error above: roadmap 53) */
            else if (res && *res) snprintf(buf, sizeof buf, "Turn failed: %.480s\n", res);
            else snprintf(buf, sizeof buf, "Turn failed (%s)\n", sub ? sub : "error");
            out(buf, &ST_ERR);
            if (fix[0]) { snprintf(buf, sizeof buf, "%.500s\n", fix); out(buf, &ST_INFO); }
        } else {
            const char *speed = jstr(cJSON_GetObjectItemCaseSensitive(j, "usage"), "speed");   /* Claude Code ran it fast (roadmap 89a) */
            snprintf(buf, sizeof buf, "Done in %.1fs  \xC2\xB7  $%.4f%s%s\n",
                     cJSON_IsNumber(dur) ? dur->valuedouble / 1000.0 : 0.0,
                     cJSON_IsNumber(cost) ? cost->valuedouble : 0.0, speed && !strcmp(speed, "fast") ? "  \xC2\xB7  fast" : "", ran_on);
            out(buf, &ST_FOOTER);
        }
        if (unchecked) { snprintf(buf, sizeof buf, "%.500s\n", uw); out(buf, &ST_INFO); }
    }
}



void span_add(Thread *t, long start, long end, int event, int kind, const char *code, size_t len)
{
    if (!t || end <= start) return;
    if (t->view.nspans == t->view.cspans) {
        t->view.cspans = t->view.cspans ? t->view.cspans * 2 : 64;
        t->view.spans = realloc(t->view.spans, t->view.cspans * sizeof *t->view.spans);
    }
    struct Span *sp = &t->view.spans[t->view.nspans++];
    sp->start = start;
    sp->end = end;
    sp->event = event;
    sp->kind = kind;
    sp->code = NULL;
    if (code) { sp->code = malloc(len + 1); memcpy(sp->code, code, len); sp->code[len] = 0; }
}

void spans_clear(Thread *t)
{
    for (int i = 0; i < t->view.nspans; i++) free(t->view.spans[i].code);
    t->view.nspans = 0;
}

void out_mark_code(const char *code, size_t len, long start, long end)
{
    if (g_span_thread) span_add(g_span_thread, start, end, g_span_thread->nevents - 1, SPAN_CODE, code, len);
}

static int event_kind(const cJSON *j)
{
    const char *c3 = jstr(j, "c3"), *type = jstr(j, "type");
    if (c3 && !strcmp(c3, "user")) return SPAN_EVENT_USER;
    if ((c3 && (!strcmp(c3, "text") || !strcmp(c3, "reasoning"))) || (type && !strcmp(type, "assistant"))) return SPAN_EVENT_REPLY;
    return SPAN_EVENT_OTHER;
}

/* Render one event (already appended to the log as event #t->nevents-1) and remember where it went. */
BOOL edit_at_bottom(HWND e)
{
    SCROLLINFO si = { sizeof si, SIF_ALL, 0, 0, 0, 0, 0 };
    if (!GetScrollInfo(e, SB_VERT, &si) || si.nMax == 0 || (int)si.nPage > si.nMax) return TRUE;
    return si.nPos + (int)si.nPage >= si.nMax - S(40);
}

/* Remember which message is at the top of the view (character offsets drift when code blocks re-pad). */
void scroll_capture(Thread *t)
{
    if (!t || !t->view.edit || !t->view.nspans) return;
    t->view.scroll_bottom = edit_at_bottom(t->view.edit);
    POINTL tl = { S(8), S(6) };   /* the character at the top-left of the view */
    long cp = (long)SendMessageW(t->view.edit, EM_CHARFROMPOS, 0, (LPARAM)&tl);
    for (int i = 0; i < t->view.nspans; i++) {
        const struct Span *sp = &t->view.spans[i];
        if (sp->kind == SPAN_CODE || sp->kind == SPAN_LINK) continue;
        if (cp >= sp->start && cp < sp->end) { t->view.scroll_event = sp->event; return; }
    }
}

/* Put character cp at the top of the view, in exact pixels (line counts drift with paragraph spacing). */
void scroll_to_cp(HWND e, long cp)
{
    POINTL at;
    POINT pos;
    SendMessageW(e, EM_POSFROMCHAR, (WPARAM)&at, cp);   /* where it is now, in client pixels */
    SendMessageW(e, EM_GETSCROLLPOS, 0, (LPARAM)&pos);   /* current scroll offset, in document pixels */
    pos.y += at.y - S(6);
    if (pos.y < 0) pos.y = 0;
    SendMessageW(e, EM_SETSCROLLPOS, 0, (LPARAM)&pos);
}

void scroll_restore(Thread *t)
{
    if (!t || !t->view.edit) return;
    if (t->view.scroll_bottom) { SendMessageW(t->view.edit, WM_VSCROLL, SB_BOTTOM, 0); return; }
    for (int i = 0; i < t->view.nspans; i++)
        if (t->view.spans[i].event >= t->view.scroll_event && t->view.spans[i].kind != SPAN_CODE && t->view.spans[i].kind != SPAN_LINK) {
            scroll_to_cp(t->view.edit, t->view.spans[i].start);
            return;
        }
    SendMessageW(t->view.edit, WM_VSCROLL, SB_BOTTOM, 0);
}


void render_logged(Thread *t, const cJSON *j)
{
    if (t->view.sd_active && t->view.sd_start >= 0) {
        draft_erase(t);
        t->view.sd_dirty = TRUE;
        SetTimer(g_hwnd, TIMER_STREAM, 50, NULL);
    }
    g_span_thread = t;
    const cJSON *tsv = cJSON_GetObjectItemCaseSensitive(j, "c3ts");
    g_event_ts = cJSON_IsNumber(tsv) ? (long long)tsv->valuedouble : (t->nevents > 0 && t->view.edit && !g_rendering_all ? now_unix() : 0);
    long start = out_pos();
    if (t->nbm && is_bookmarked(t, t->nevents - 1)) {   /* a bookmark marker above the message */
        Style bs = ST_INFO;
        bs.fg = C_ACCENT;
        bs.italic = FALSE;
        bs.bold = TRUE;
        out_para(0, TW(120), 0);
        out("\xE2\x98\x85 Bookmark\n", &bs);
    }
    render_event(t, j);
    span_add(t, start, out_pos(), t->nevents - 1, event_kind(j), NULL, 0);
    g_span_thread = NULL;
}
