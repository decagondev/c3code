/* c3code core: an event hub for server-sent events. Publishers (any thread) hand it lines of JSON; each subscriber (a
 * connection's thread) takes them, already in SSE form, waiting until there are some. A subscriber that falls behind
 * loses the oldest events and is told so, never blocking the publisher. Portable C on the platform's semaphores. */
#ifndef C3_SSE_HUB_H
#define C3_SSE_HUB_H

typedef struct SseHub SseHub;
typedef struct SseSub SseSub;

SseHub *sse_hub_new(void);
SseSub *sse_subscribe(SseHub *h);               /* NULL when there are too many subscribers */
void sse_unsubscribe(SseHub *h, SseSub *s);
void sse_publish(SseHub *h, const char *json);  /* one event, to every subscriber */
int sse_subscribers(SseHub *h);
/* Wait up to ms for events: "data: ...\n\n" blocks, oldest first (a new string), or NULL if none came. *lost is set when
 * some were dropped since the last take (the subscriber should re-read the state). */
char *sse_take(SseSub *s, unsigned ms, int *lost);

#endif
