/* c3code work: a desktop thread published to a team server (roadmap 15b), portable. The desktop pushes its conversation
 * (as Markdown, when it changes), whether it's working, and the approval it waits for; the server keeps what the team
 * does for the desktop to pull: comments, messages to send (people with control), stop, an approval's answer, and a
 * take-over (someone continuing it on the server). This is that pull's format, the words the desktop writes into its
 * conversation, and the take-over's first prompt. */
#ifndef C3_MIRROR_CORE_H
#define C3_MIRROR_CORE_H

enum { MN_COMMENT, MN_SEND, MN_STOP };
#define MIRROR_NOTES 24
typedef struct { int kind; char who[40], text[2000]; } MirrorNote;
typedef struct {
    MirrorNote n[MIRROR_NOTES];
    int nn;
    int answer;                 /* the approval's answer: -1 none, else 0 allow, 1 always, 2 deny */
    char answer_who[40];
    char took_who[40];          /* someone took it over on the server ("" not) */
    int took_thread;            /* ... into this server thread */
} MirrorPull;

void mirror_pull_clear(MirrorPull *p);
int mirror_pull_add(MirrorPull *p, int kind, const char *who, const char *text);   /* 0 when full */
char *mirror_pull_json(const MirrorPull *p);           /* the server's reply (a new string) */
int mirror_pull_parse(const char *json, MirrorPull *p);   /* the desktop's side; 0 if it isn't one */
/* what the desktop writes into the conversation for a note: "Bo commented on the team server: ..." (a new string) */
char *mirror_note_line(const MirrorNote *n);
/* the take-over's first message on the server: who started it, its title, the conversation so far (the last part) */
char *mirror_takeover_prompt(const char *owner, const char *title, const char *markdown);

#endif
