/* c3code work: the cost of one turn, from one log line (see usage_line.h). */
#include "work/usage_line.h"
#include "cJSON.h"
#include <string.h>
#include <time.h>

int usage_line(const char *p, double *cost, double *tok, long long *ts)
{
    *cost = *tok = 0;
    *ts = -1;
    if (!p || (!strstr(p, "\"result\"") && !strstr(p, "\"done\""))) return 0;   /* cheap pre-check */
    cJSON *j = cJSON_Parse(p);
    if (!j) return 0;
    const cJSON *ty = cJSON_GetObjectItemCaseSensitive(j, "type"), *c3 = cJSON_GetObjectItemCaseSensitive(j, "c3");
    int claude = cJSON_IsString(ty) && !strcmp(ty->valuestring, "result");
    int done = cJSON_IsString(c3) && !strcmp(c3->valuestring, "done");
    if (!claude && !done) { cJSON_Delete(j); return 0; }
    if (claude) {
        const cJSON *c = cJSON_GetObjectItemCaseSensitive(j, "total_cost_usd");
        if (cJSON_IsNumber(c)) *cost = c->valuedouble;
        static const char *keys[] = { "input_tokens", "output_tokens", "cache_read_input_tokens", "cache_creation_input_tokens" };
        const cJSON *u = cJSON_GetObjectItemCaseSensitive(j, "usage");
        for (int k = 0; k < 4; k++) { const cJSON *v = cJSON_GetObjectItemCaseSensitive(u, keys[k]); if (cJSON_IsNumber(v)) *tok += v->valuedouble; }
    } else {
        const cJSON *c = cJSON_GetObjectItemCaseSensitive(j, "cost"), *k = cJSON_GetObjectItemCaseSensitive(j, "tokens");
        if (cJSON_IsNumber(c)) *cost = c->valuedouble;
        if (cJSON_IsNumber(k)) *tok = k->valuedouble;
    }
    const cJSON *t = cJSON_GetObjectItemCaseSensitive(j, "c3ts");
    if (cJSON_IsNumber(t)) *ts = (long long)t->valuedouble;
    cJSON_Delete(j);
    return 1;
}

int usage_days_between(long long earlier, long long later)
{
    time_t a = (time_t)later, b = (time_t)earlier;
    struct tm ta = *localtime(&a), tb = *localtime(&b);
    ta.tm_hour = ta.tm_min = ta.tm_sec = 0;
    tb.tm_hour = tb.tm_min = tb.tm_sec = 0;
    ta.tm_isdst = tb.tm_isdst = -1;
    return (int)((mktime(&ta) - mktime(&tb) + 43200) / 86400);
}
