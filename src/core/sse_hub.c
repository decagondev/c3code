/* c3code core: an event hub for server-sent events (see sse_hub.h). */
#include "core/sse_hub.h"
#include "platform/platform.h"
#include <stdlib.h>
#include <string.h>

#define SSE_MAX_SUBS 32
#define SSE_QUEUE 256

struct SseHub;
struct SseSub { char *q[SSE_QUEUE]; int head, n, lost; PlSem *wake; struct SseHub *hub; };
struct SseHub { PlSem *lock; SseSub *subs[SSE_MAX_SUBS]; int nsubs; };

static void lock(SseHub *h) { pl_sem_wait(h->lock); }
static void unlock(SseHub *h) { pl_sem_post(h->lock); }

SseHub *sse_hub_new(void)
{
    SseHub *h = calloc(1, sizeof *h);
    h->lock = pl_sem_new();
    pl_sem_post(h->lock);   /* a semaphore at one is a lock */
    return h;
}

SseSub *sse_subscribe(SseHub *h)
{
    lock(h);
    SseSub *s = NULL;
    if (h->nsubs < SSE_MAX_SUBS) { s = calloc(1, sizeof *s); s->wake = pl_sem_new(); s->hub = h; h->subs[h->nsubs++] = s; }
    unlock(h);
    return s;
}

void sse_unsubscribe(SseHub *h, SseSub *s)
{
    if (!s) return;
    lock(h);
    for (int i = 0; i < h->nsubs; i++) if (h->subs[i] == s) { h->subs[i] = h->subs[--h->nsubs]; break; }
    for (int i = 0; i < s->n; i++) free(s->q[(s->head + i) % SSE_QUEUE]);
    unlock(h);
    pl_sem_free(s->wake);
    free(s);
}

int sse_subscribers(SseHub *h) { lock(h); int n = h->nsubs; unlock(h); return n; }

void sse_publish(SseHub *h, const char *json)
{
    if (!json) return;
    size_t L = strlen(json);
    lock(h);
    for (int i = 0; i < h->nsubs; i++) {
        SseSub *s = h->subs[i];
        if (s->n == SSE_QUEUE) { free(s->q[s->head]); s->head = (s->head + 1) % SSE_QUEUE; s->n--; s->lost = 1; }   /* behind: the oldest goes */
        char *e = malloc(L + 9);
        memcpy(e, "data: ", 6);
        memcpy(e + 6, json, L);
        memcpy(e + 6 + L, "\n\n", 3);
        s->q[(s->head + s->n) % SSE_QUEUE] = e;
        s->n++;
        pl_sem_post(s->wake);
    }
    unlock(h);
}

char *sse_take(SseSub *s, unsigned ms, int *lost)
{
    if (lost) *lost = 0;
    pl_sem_wait_ms(s->wake, ms);   /* posted once per event: one take drains them all; extra posts only wake it early */
    SseHub *h = s->hub;
    lock(h);
    size_t len = 0;
    for (int i = 0; i < s->n; i++) len += strlen(s->q[(s->head + i) % SSE_QUEUE]);
    char *out = NULL;
    if (s->n) {
        out = malloc(len + 1);
        size_t at = 0;
        for (int i = 0; i < s->n; i++) {
            char *e = s->q[(s->head + i) % SSE_QUEUE];
            size_t L = strlen(e);
            memcpy(out + at, e, L);
            at += L;
            free(e);
        }
        out[at] = 0;
        s->head = s->n = 0;
    }
    if (lost) *lost = s->lost;
    s->lost = 0;
    unlock(h);
    return out;
}
