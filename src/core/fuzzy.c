/* c3code core: fuzzy matching (see fuzzy.h). */
#include "core/fuzzy.h"
#include <ctype.h>

static int low(int c) { return c >= 'A' && c <= 'Z' ? c - 'A' + 'a' : c; }

int fuzzy_score(const char *q, const char *t)
{
    if (!q || !*q) return 0;
    if (!t) return -1;
    int score = 0, run = 0, first = -1, i = 0;
    const char *tp = t;
    for (const char *qp = q; *qp; qp++) {
        if (*qp == ' ') continue;
        int found = 0;
        for (; *tp; tp++, i++) {
            if (low((unsigned char)*tp) == low((unsigned char)*qp)) {
                int start = tp == t || !isalnum((unsigned char)tp[-1]) || (isupper((unsigned char)*tp) && islower((unsigned char)tp[-1]));
                score += 10 + (start ? 15 : 0) + run * 20;   /* letters together count most: "sp" is Spending */
                run++;
                if (first < 0) first = i;
                tp++; i++;
                found = 1;
                break;
            }
            run = 0;
        }
        if (!found) return -1;
    }
    score -= first > 0 ? (first < 20 ? first : 20) : 0;   /* earlier is better */
    if (first == 0) score += 10;   /* from the very start */
    return score < 1 ? 1 : score;
}
