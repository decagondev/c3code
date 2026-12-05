/* c3code work: what's running now (roadmap 66). See running_now.h. */
#include "work/running_now.h"
#include <stdio.h>
#include <string.h>

void rn_clear(RunNow *r) { memset(r, 0, sizeof *r); }

static void one_line(char *dst, size_t cap, const char *s, size_t n)   /* control characters as spaces, trimmed, cut */
{
    while (n && (*s == ' ' || *s == '\t')) { s++; n--; }
    while (n && (s[n - 1] == ' ' || s[n - 1] == '\t' || s[n - 1] == '\r')) n--;
    size_t k = 0;
    for (size_t i = 0; i < n && k + 1 < cap; i++) {
        unsigned char c = (unsigned char)s[i];
        if (c == 0x1b) {   /* a terminal's colour codes: dropped */
            if (i + 1 < n && s[i + 1] == '[') { i += 2; while (i < n && !((s[i] >= '@' && s[i] <= '~'))) i++; }
            continue;
        }
        dst[k++] = c < 0x20 ? ' ' : (char)c;
    }
    if (k + 1 >= cap && cap > 4) { k = cap - 4; while (k && ((unsigned char)dst[k] & 0xC0) == 0x80) k--; memcpy(dst + k, "...", 3); k += 3; }   /* (not in the middle of a character) */
    dst[k] = 0;
}

void rn_step(RunNow *r, const char *id, const char *summary, long long now_ms)
{
    rn_think_done(r);
    r->held[0] = 0;   /* (it moved on: the reply isn't held) */
    snprintf(r->step_id, sizeof r->step_id, "%s", id ? id : "");
    one_line(r->step, sizeof r->step, summary ? summary : "a step", strlen(summary ? summary : "a step"));
    r->step_since = now_ms;
    r->out[0] = 0;
}

void rn_progress(RunNow *r, const char *id, const char *tool, double secs, long long now_ms)
{
    if (!r->step[0] || (id && strcmp(id, r->step_id))) rn_step(r, id, tool, now_ms);   /* (its tool_use not seen: its name) */
    if (secs >= 0) r->step_since = now_ms - (long long)(secs * 1000);
}

void rn_output(RunNow *r, const char *id, const char *delta)
{
    if (!delta || (id && r->step_id[0] && strcmp(id, r->step_id))) return;
    const char *end = delta + strlen(delta), *e = end;
    while (e > delta && (e[-1] == '\n' || e[-1] == '\r' || e[-1] == ' ')) e--;   /* its last line with something on it */
    if (e == delta) return;
    const char *b = e;
    while (b > delta && b[-1] != '\n' && b[-1] != '\r') b--;
    one_line(r->out, sizeof r->out, b, (size_t)(e - b));
}

void rn_step_done(RunNow *r, const char *id)
{
    if (id && r->step_id[0] && strcmp(id, r->step_id)) return;
    r->step_id[0] = r->step[0] = r->out[0] = 0;
    r->step_since = 0;
}

void rn_hook(RunNow *r, const char *event, const char *name)
{
    r->hook_out[0] = 0;
    if (!event) { r->hook[0] = 0; return; }
    size_t el = strlen(event);
    if (name && !strncmp(name, event, el) && name[el] == ':') {   /* Claude Code names it by its event and matcher (roadmap 92) */
        if (name[el + 1]) snprintf(r->hook, sizeof r->hook, "the %.80s hook for %.100s", event, name + el + 1);
        else snprintf(r->hook, sizeof r->hook, "the %.80s hook", event);
    } else if (name && *name && strcmp(name, event)) snprintf(r->hook, sizeof r->hook, "the %.80s hook (%.100s)", event, name);
    else snprintf(r->hook, sizeof r->hook, "the %.80s hook", event);
}

void rn_hook_output(RunNow *r, const char *output)
{
    if (!output) return;
    size_t n = strlen(output);
    for (;;) {   /* its last line with something on it */
        while (n && (output[n - 1] == '\n' || output[n - 1] == '\r' || output[n - 1] == ' ' || output[n - 1] == '\t')) n--;
        size_t b = n;
        while (b && output[b - 1] != '\n') b--;
        char line[sizeof r->hook_out];
        one_line(line, sizeof line, output + b, n - b);
        if (line[0] || !b) { snprintf(r->hook_out, sizeof r->hook_out, "%s", line); return; }
        n = b;
    }
}

void rn_think_done(RunNow *r) { r->thinking = 0; r->think_tokens = 0; r->think_sum[0] = r->think_head[0] = 0; }

void rn_think_tokens(RunNow *r, long long estimated)
{
    r->thinking = 1;
    if (estimated > 0) r->think_tokens = estimated;
}

void rn_think_raw(RunNow *r) { r->thinking = 1; }   /* (a summary's heading, if one came, stays) */
void rn_think_part(RunNow *r) { r->thinking = 1; r->think_sum[0] = 0; }   /* (the heading so far stays until the new one comes) */

void rn_think_text(RunNow *r, const char *delta)
{
    r->thinking = 1;
    if (!delta) return;
    size_t L = strlen(r->think_sum);
    snprintf(r->think_sum + L, sizeof r->think_sum - L, "%s", delta);
    const char *s = r->think_sum;
    while (*s == ' ' || *s == '\n') s++;
    if (strncmp(s, "**", 2)) return;   /* a heading is its first line, in bold */
    const char *e = strstr(s + 2, "**");
    if (!e || e == s + 2) return;   /* (not all of it yet) */
    one_line(r->think_head, sizeof r->think_head, s + 2, (size_t)(e - s - 2));
}

void rn_held(RunNow *r, const char *const *reasons, int n)
{
    if (n < 0) { r->held[0] = 0; return; }
    size_t L = (size_t)snprintf(r->held, sizeof r->held, "Codex is checking the reply before it shows it");
    for (int i = 0; i < n && L + 4 < sizeof r->held; i++) {
        char one[100];
        one_line(one, sizeof one, reasons[i] ? reasons[i] : "", strlen(reasons[i] ? reasons[i] : ""));
        if (!one[0]) continue;
        L += (size_t)snprintf(r->held + L, sizeof r->held - L, "%s%s", strchr(r->held, '(') ? ", " : " (", one);
    }
    if (strchr(r->held, '(') && L + 1 < sizeof r->held) snprintf(r->held + L, sizeof r->held - L, ")");
}

static void thousands(long long n, char *out, size_t cap)   /* 12345 -> "12,345" */
{
    char d[32];
    int L = snprintf(d, sizeof d, "%lld", n);
    size_t o = 0;
    for (int i = 0; i < L && o + 2 < cap; i++) {
        if (i && (L - i) % 3 == 0) out[o++] = ',';
        out[o++] = d[i];
    }
    out[o] = 0;
}

int rn_words(const RunNow *r, long long now_ms, char *out, size_t cap)
{
    if (!cap) return 0;
    out[0] = 0;
    if (r->hook[0] && r->hook_out[0]) snprintf(out, cap, "Running %s: %s", r->hook, r->hook_out);
    else if (r->hook[0]) snprintf(out, cap, "Running %s", r->hook);
    else if (r->held[0]) snprintf(out, cap, "%s", r->held);
    else if (r->thinking && r->think_head[0]) snprintf(out, cap, "Thinking: %s", r->think_head);
    else if (r->thinking && r->think_tokens > 0) { char n[32]; thousands(r->think_tokens, n, sizeof n); snprintf(out, cap, "Thinking, about %s token%s so far", n, r->think_tokens == 1 ? "" : "s"); }
    else if (r->thinking) snprintf(out, cap, "Thinking");
    else if (r->step[0] && r->out[0]) snprintf(out, cap, "Running %s: %s", r->step, r->out);
    else if (r->step[0] && now_ms - r->step_since >= 3000) {
        long long s = (now_ms - r->step_since) / 1000;
        if (s < 60) snprintf(out, cap, "Running %s: %lld s so far", r->step, s);
        else snprintf(out, cap, "Running %s: %lld min %02lld s so far", r->step, s / 60, s % 60);
    }
    else if (r->review[0]) snprintf(out, cap, "Codex is reviewing %s", r->review);
    else if (r->goal[0]) snprintf(out, cap, "%s", r->goal);
    return out[0] != 0;
}
