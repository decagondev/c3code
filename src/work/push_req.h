/* c3code work: phone notification requests (ntfy, Telegram): the URL, headers and body to POST. Portable C. */
#ifndef C3_PUSH_REQ_H
#define C3_PUSH_REQ_H

typedef struct { char url[600]; char headers[400]; char *body; } PushReq;

/* ntfy: POST the message to the topic's address (https://ntfy.sh/<topic>, or your own server), the title in a header. */
int push_ntfy(const char *topic_url, const char *title, const char *message, const char *tags, PushReq *out);
/* Telegram: POST JSON to <api>/bot<token>/sendMessage (api: https://api.telegram.org unless a test points elsewhere). */
int push_telegram(const char *api, const char *token, const char *chat_id, const char *title, const char *message, PushReq *out);
void push_req_free(PushReq *r);

#endif
