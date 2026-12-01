/* c3code work: what a Claude step says (roadmap 82); see tool_detail.h. Claude Code 2.1.332's tools, as its Agent
 * SDK 0.3.333 (sdk-tools.d.ts) gives their inputs. */
#include "work/tool_detail.h"
#include <stdio.h>
#include <string.h>

static const char *s_(const cJSON *o, const char *k)
{
    const cJSON *v = cJSON_GetObjectItemCaseSensitive(o, k);
    return cJSON_IsString(v) && *v->valuestring ? v->valuestring : NULL;
}

static void one_line(char *s)   /* a detail is one line */
{
    for (; *s; s++) if (*s == '\n' || *s == '\r' || *s == '\t') *s = ' ';
}

static void after(char *out, size_t cap, long long secs)   /* "20 min", "45 s", "2 h", "1 h 30 min" */
{
    if (secs < 60) snprintf(out, cap, "%lld s", secs < 0 ? 0 : secs);
    else if (secs < 3600) snprintf(out, cap, "%lld min", (secs + 30) / 60);
    else if ((secs % 3600) < 60) snprintf(out, cap, "%lld h", secs / 3600);
    else snprintf(out, cap, "%lld h %lld min", secs / 3600, (secs % 3600 + 30) / 60);
}

int td_own(const char *name, const cJSON *in, char *out, size_t cap)
{
    if (!name || !out || cap < 2) return 0;
    out[0] = 0;
    const char *a, *b;
    if (!strcmp(name, "Skill")) {
        if (!(a = s_(in, "skill"))) return 0;
        snprintf(out, cap, "%s%s%s", a, s_(in, "args") ? " " : "", s_(in, "args") ? s_(in, "args") : "");
    } else if (!strcmp(name, "ScheduleWakeup")) {
        if (cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(in, "stop"))) snprintf(out, cap, "stop");
        else {
            const cJSON *d = cJSON_GetObjectItemCaseSensitive(in, "delaySeconds");
            char w[40] = "";
            if (cJSON_IsNumber(d)) { char t[32]; after(t, sizeof t, (long long)d->valuedouble); snprintf(w, sizeof w, "in %s", t); }
            a = s_(in, "reason");
            if (!w[0] && !a) return 0;
            snprintf(out, cap, "%s%s%s", w, w[0] && a ? ": " : "", a ? a : "");
        }
    } else if (!strcmp(name, "CronCreate")) {
        if (!(a = s_(in, "cron"))) return 0;
        b = s_(in, "prompt");
        snprintf(out, cap, "%s%s%s", a, b ? " " : "", b ? b : "");
    } else if (!strcmp(name, "CronDelete")) {
        if (!(a = s_(in, "id"))) return 0;
        snprintf(out, cap, "%s", a);
    } else if (!strcmp(name, "TaskGet")) {
        if (!(a = s_(in, "taskId"))) return 0;
        snprintf(out, cap, "#%s", a);
    } else if (!strcmp(name, "TaskStop")) {
        if (!(a = s_(in, "task_id")) && !(a = s_(in, "shell_id"))) return 0;
        snprintf(out, cap, "%s", a);
    } else if (!strcmp(name, "PushNotification")) {
        if (!(a = s_(in, "message"))) return 0;
        snprintf(out, cap, "%s", a);
    } else if (!strcmp(name, "SendMessage")) {
        if (!(a = s_(in, "to"))) return 0;
        snprintf(out, cap, "to %s", a);
    } else if (!strcmp(name, "NotebookEdit")) {
        if (!(a = s_(in, "notebook_path"))) return 0;
        snprintf(out, cap, "%s", a);
    } else if (!strcmp(name, "ExitWorktree")) {
        if (!(a = s_(in, "action"))) return 0;
        snprintf(out, cap, "%s", !strcmp(a, "keep") ? "keep it" : !strcmp(a, "remove") ? "remove it" : a);
    } else if (!strcmp(name, "EnterWorktree")) {
        if (!(a = s_(in, "name")) && !(a = s_(in, "path"))) return 0;
        snprintf(out, cap, "%s", a);
    } else if (!strcmp(name, "Workflow")) {
        if (!(a = s_(in, "title")) && !(a = s_(in, "name"))) return 0;
        snprintf(out, cap, "%s", a);
    } else if (!strcmp(name, "TaskCreate")) {
        if (!(a = s_(in, "subject"))) return 0;
        snprintf(out, cap, "%s", a);
    } else if (!strcmp(name, "TaskUpdate")) {
        if (!(a = s_(in, "taskId"))) return 0;
        b = s_(in, "status") ? s_(in, "status") : s_(in, "subject");
        snprintf(out, cap, "#%s%s%s", a, b ? " " : "", b ? b : "");
    } else if (!strcmp(name, "ReportFindings")) {
        const cJSON *f = cJSON_GetObjectItemCaseSensitive(in, "findings");
        if (!cJSON_IsArray(f)) return 0;
        int n = cJSON_GetArraySize(f);
        if (n) snprintf(out, cap, "%d finding%s", n, n == 1 ? "" : "s");
        else snprintf(out, cap, "no findings");
    } else return 0;
    one_line(out);
    return 1;
}

const char *td_detail(const char *name, const cJSON *in, const char *const *keys, char *buf, size_t cap)
{
    if (td_own(name, in, buf, cap)) return buf;
    for (int i = 0; keys && keys[i]; i++) if (s_(in, keys[i])) return s_(in, keys[i]);
    return NULL;
}
