#include "app/c3.h"

/* this file's own functions */
static size_t draft_stable_end(const char *s, size_t n);
static void draft_draw(Thread *t);

/* c3code: ui/streaming.c. Part of the single translation unit built from src/main.c (see ARCHITECTURE.md). */

/* ---------- live streaming drafts ---------- */

/* The end of the last complete block in s: just after a blank line, outside code fences, where the
 * next line has started and begins a new top-level block (not a list item, table row, quote or
 * indented continuation, which may still belong to the block above). */
static size_t draft_stable_end(const char *s, size_t n)
{
    size_t best = 0;
    BOOL fence = FALSE;
    for (size_t i = 0; i < n; ) {
        size_t e = i;
        while (e < n && s[e] != '\n') e++;
        if (e >= n) break;   /* the last line is still being written */
        size_t k = i;
        while (k < e && k - i < 3 && s[k] == ' ') k++;
        if (e - k >= 3 && (!strncmp(s + k, "```", 3) || !strncmp(s + k, "~~~", 3))) fence = !fence;
        BOOL blank = TRUE;
        for (size_t q = i; q < e; q++) if (s[q] != ' ' && s[q] != '\t' && s[q] != '\r') blank = FALSE;
        size_t next = e + 1;
        if (blank && !fence && i > 0 && next < n) {
            const char *nx = s + next;
            size_t left = n - next;
            BOOL cont = nx[0] == ' ' || nx[0] == '\t' || nx[0] == '|' || nx[0] == '>' || nx[0] == '\n' ||
                        ((nx[0] == '-' || nx[0] == '*' || nx[0] == '+') && (left < 2 || nx[1] == ' '));
            if (!cont && nx[0] >= '0' && nx[0] <= '9') {   /* "12. item" continues an ordered list */
                size_t d = 0;
                while (d < left && nx[d] >= '0' && nx[d] <= '9') d++;
                if (d >= left || nx[d] == '.' || nx[d] == ')') cont = TRUE;
            }
            if (!cont) best = next;
        }
        i = e + 1;
    }
    return best;
}

void draft_erase(Thread *t)   /* remove the drawn draft (stays active) */
{
    if (!t->view.edit || t->view.sd_start < 0) return;
    HWND keep = g_output;
    g_output = t->view.edit;
    out_begin();
    CHARRANGE cr = { t->view.sd_start, -1 };
    SendMessageW(t->view.edit, EM_EXSETSEL, 0, (LPARAM)&cr);
    SendMessageW(t->view.edit, EM_REPLACESEL, FALSE, (LPARAM)L"");
    out_end();
    g_output = keep;
    t->view.sd_start = -1;
    t->view.sd_frozen = 0;
    t->view.sd_tail_start = -1;
    t->view.sd_pending = 0;
}

static void draft_draw(Thread *t)
{
    if (!t->view.edit || !t->view.sd_active) return;
    HWND keep = g_output;
    g_output = t->view.edit;
    out_begin();
    if (t->view.sd_start < 0) {   /* first draw (or after stepping aside): header, opening gap */
        if (t->need_header) {   /* the header is permanent: the final message won't repeat it */
            out_para(0, TW(180), TW(50));
            out_header(k_prov_names_a[t->provider], &ST_AI_HDR, now_unix());
            t->need_header = FALSE;
            t->view.after_header = TRUE;
        }
        t->view.sd_start = out_pos();
        if (!t->view.after_header) out_para(0, TW(60), 0);
        t->view.sd_frozen = 0;
        t->view.sd_pending = 0;
        t->view.sd_tail_start = out_pos();
    } else {   /* drop the paragraph still being written; frozen paragraphs stay as they are */
        CHARRANGE cr = { t->view.sd_tail_start, -1 };
        SendMessageW(t->view.edit, EM_EXSETSEL, 0, (LPARAM)&cr);
        SendMessageW(t->view.edit, EM_REPLACESEL, FALSE, (LPARAM)L"");
    }
    struct Thread *span_keep = g_span_thread;
    g_span_thread = NULL;   /* a draft has no spans or links: it's replaced by the real message */
    size_t stable = draft_stable_end(t->view.sd_text ? t->view.sd_text : "", t->view.sd_len);
    if (stable > t->view.sd_frozen) {   /* paragraphs that are now complete: draw them for good */
        char *chunk = malloc(stable - t->view.sd_frozen + 1);
        memcpy(chunk, t->view.sd_text + t->view.sd_frozen, stable - t->view.sd_frozen);
        chunk[stable - t->view.sd_frozen] = 0;
        t->view.sd_pending = render_markdown_chunk(chunk, 0, t->view.sd_pending);
        free(chunk);
        t->view.sd_frozen = stable;
        t->view.sd_tail_start = out_pos();
    }
    if (t->view.sd_len > t->view.sd_frozen) {   /* the paragraph being written */
        size_t n = t->view.sd_len - t->view.sd_frozen;
        char *tail = malloc(n + 1);
        memcpy(tail, t->view.sd_text + t->view.sd_frozen, n);
        tail[n] = 0;
        /* hold back a half-written table row or code fence: it would render as plain text for a frame
         * and then jump into place */
        char *last = strrchr(tail, '\n');
        char *ll = last ? last + 1 : tail;
        while (*ll == ' ') ll++;
        if (*ll == '|' || !strncmp(ll, "```", 3) || !strncmp(ll, "~~~", 3)) *(last ? last + 1 : tail) = 0;
        if (*tail) render_markdown_chunk(tail, 0, t->view.sd_pending);
        free(tail);
    }
    g_span_thread = span_keep;
    out_end();
    g_output = keep;
    t->view.sd_dirty = FALSE;
}

void draft_begin(Thread *t)
{
    if (t->view.sd_active) return;
    t->view.sd_active = TRUE;
    t->view.sd_len = 0;
    if (t->view.sd_text) t->view.sd_text[0] = 0;
    t->view.sd_start = -1;
    t->view.sd_tail_start = -1;
    t->view.sd_frozen = 0;
    t->view.sd_pending = 0;
}

void draft_append(Thread *t, const char *s)
{
    if (!s || !*s) return;
    if (!t->view.sd_active) draft_begin(t);
    buf_add(&t->view.sd_text, &t->view.sd_len, &t->view.sd_cap, s, strlen(s));
    if (!t->view.sd_dirty) {
        t->view.sd_dirty = TRUE;
        SetTimer(g_hwnd, TIMER_STREAM, 50, NULL);
    }
}

/* The complete message arrived (or the draft is abandoned): remove it. */
void draft_discard(Thread *t)
{
    if (!t->view.sd_active) return;
    draft_erase(t);
    t->view.sd_active = t->view.sd_dirty = FALSE;
    t->view.sd_len = 0;
}

/* The turn ended without a complete message (e.g. interrupted mid-sentence): keep what was written. */
void draft_commit(Thread *t)
{
    if (!t->view.sd_active) return;
    char *text = t->view.sd_len ? xstrdup(t->view.sd_text) : NULL;
    draft_discard(t);
    if (text) emit_c3(t, c3_event("text", text));
    free(text);
}

void stream_tick(void)
{
    BOOL more = FALSE;
    for (int i = 0; i < g_nthreads; i++) {
        Thread *t = g_threads[i];
        if (!t->view.sd_dirty) continue;
        if (t == g_cur && t->view.edit) draft_draw(t);   /* background drafts are drawn when you switch to them */
        else more = TRUE;
    }
    (void)more;
    KillTimer(g_hwnd, TIMER_STREAM);
}

/* Rebuild a thread's transcript from its event log at the current width. */
void thread_render_all(Thread *t)
{
    if (!t->view.edit) t->view.edit = create_transcript();
    else if (t->view.nspans) scroll_capture(t);   /* keep your place across a re-flow */
    g_rendering_all = TRUE;
    g_output = t->view.edit;
    out_begin();
    SetWindowTextW(t->view.edit, L"");
    /* Replacing a RichEdit's text resets its zoom on Windows: re-apply it before laying anything out
     * (code blocks and tables are measured at the current zoom). */
    SendMessageW(t->view.edit, EM_SETZOOM, g_zoom, 100);
    t->need_header = FALSE;
    t->view.after_header = FALSE;
    t->tool_pos = 0;
    memset(t->tools, 0, sizeof t->tools);
    spans_clear(t);
    t->nevents = 0;
    if (t->remote_id) {   /* a thread on a c3code server: its conversation, as the server tells it */
        char head[300];
        snprintf(head, sizeof head, "Running on the c3code server at %s:%d (thread %d)\n", t->remote_host, t->remote_port, t->remote_id);
        out_para(0, TW(20), TW(10));
        out(head, &ST_INFO);
        if (t->remote_md && *t->remote_md) render_markdown(t->remote_md, 0);
        else { out_para(0, TW(10), 0); out("Nothing yet: write a message below.\n", &ST_INFO); }
        g_out_at_bottom = TRUE;
        g_out_sel.cpMin = g_out_sel.cpMax = -1;
        out_end();
        t->view.rendered_width = out_width_twips();
        t->view.rendered_gen = g_render_gen;
        t->view.rendered_zoom = g_zoom;
        g_rendering_all = FALSE;
        scroll_restore(t);
        return;
    }

    wchar_t path[MAX_PATH];
    thread_log_path(t, path);
    char *text = read_file(path, NULL);
    int events = 0;
    if (text) {
        char *p = text;
        while (*p) {
            char *nl = strchr(p, '\n');
            if (nl) *nl = 0;
            if (*p) {
                t->nevents++;   /* event index = line number in the log */
                cJSON *j = cJSON_Parse(p);
                if (j) { render_logged(t, j); cJSON_Delete(j); events++; }
            }
            if (!nl) break;
            p = nl + 1;
        }
        free(text);
    }
    if (!events) render_welcome();
    if (t->view.sd_active) {   /* a reply still streaming: draw it after the log */
        t->view.sd_start = -1;
        t->view.sd_frozen = 0;
        t->view.sd_tail_start = -1;
        t->view.after_header = FALSE;
        out_end();
        draft_draw(t);
        out_begin();
    }
    g_out_at_bottom = TRUE;
    g_out_sel.cpMin = g_out_sel.cpMax = -1;
    out_end();
    t->view.rendered_width = out_width_twips();
    t->view.rendered_gen = g_render_gen;
    t->view.rendered_zoom = g_zoom;
    g_rendering_all = FALSE;
    scroll_restore(t);
}

/* Persist and render a c3-local event (user message, info line, raw output). */
