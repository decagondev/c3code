/* c3code work: shared threads (roadmap 15a), portable: the people a team server knows (a name and a token each; the
 * server's owner is its admin), and each thread's sharing: what a level lets the team do, and why not. The server
 * asks before each request; its events go only to the people who may see them. */
#ifndef C3_SHARE_CORE_H
#define C3_SHARE_CORE_H
#include <stddef.h>

/* sharing, each level with the ones before it */
enum { SH_PRIVATE, SH_WATCH, SH_COMMENT, SH_APPROVE, SH_CONTROL, SH_COUNT };
/* what someone does on a thread */
enum { SA_READ, SA_COMMENT, SA_APPROVE, SA_SEND, SA_MANAGE };   /* MANAGE: share, rename, archive, delete: its owner's */

const char *share_level_name(int level);       /* "private", "watch", "comment", "approve", "control" */
const char *share_level_words(int level);      /* "only you", "the team can watch", ... */
int share_level_parse(const char *s);          /* -1 if it isn't one */
/* may this person do that? owner: it's theirs; admin: the server's owner. why: when not, in words to show */
int share_allows(int level, int owner, int admin, int action, const char **why);
int share_visible(int level, int owner, int admin);   /* in their thread list, and their events */

#define PEOPLE_MAX 64
typedef struct { char name[40], token[40]; } Person;
int person_name_ok(const char *name, const char **why);   /* 1-39 characters: letters, digits, space, . _ - */
int people_find(const Person *ps, int n, const char *token);   /* constant-time per comparison; -1 none */
int people_by_name(const Person *ps, int n, const char *name); /* -1 none (case-insensitive) */
char *people_json(const Person *ps, int n);                    /* to save (a new string) */
int people_parse(const char *json, Person *ps, int max);       /* how many */
/* add one: its token from 16 random bytes; the new one's index, or -1 (why) */
int people_add(Person *ps, int *n, int max, const char *name, const unsigned char rnd[16], const char **why);
int people_remove(Person *ps, int *n, const char *name);       /* 1 if it was there */

#endif
