/* c3code work: phone notification requests (ntfy, Telegram): the URL, headers and body to POST. Portable C. */
#ifndef C3_PUSH_REQ_H
#define C3_PUSH_REQ_H

typedef struct { char url[600]; char headers[400]; char *body; } PushReq;

/* ntfy: POST the message to the topic's address (https://ntfy.sh/<topic>, or your own server), the title in a header. */
int push_ntfy(const char *topic_url, const char *title, const char *message, const char *tags, PushReq *out);
/* Telegram: POST JSON to <api>/bot<token>/sendMessage (api: https://api.telegram.org unless a test points elsewhere). */
int push_telegram(const char *api, const char *token, const char *chat_id, const char *title, const char *message, PushReq *out);
void push_req_free(PushReq *r);
/* The desktop's words (roadmap 115: the desktop's and c3code-server's): the title ("c3code: <thread>"); a thread that
 * needs you ("<agent> needs you", or what it is, and a detail after a colon); a turn's end ("<agent> finished its turn.",
 * "<agent>'s turn failed."). Their tags: PUSH_TAG_NEEDS, PUSH_TAG_DONE, PUSH_TAG_FAILED. */
#include <stddef.h>
#define PUSH_TAG_NEEDS "raising_hand"
#define PUSH_TAG_DONE "white_check_mark"
#define PUSH_TAG_FAILED "x"
void push_words_title(const char *thread_title, char *out, size_t cap);
void push_words_needs(const char *agent, const char *what, const char *detail, char *out, size_t cap);
void push_words_turn(const char *agent, int failed, char *out, size_t cap);
/* Quiet hours over (roadmap 117): what happened in them, in one push ("While you were away: 2 finished, 1 failed, 1 needs
 * you"); its title "c3code: a digest", its tag PUSH_TAG_DIGEST. */
#define PUSH_TAG_DIGEST "sunrise"
void push_words_digest(int done, int failed, int needs, char *out, size_t cap);

#endif
