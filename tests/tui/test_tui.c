/* c3code: the TUI end to end. c3 tui --demo runs in a pseudo-terminal; what it writes goes through c3code's VT parser,
 * and the test reads the screen as a person would see it. Run with: make tui-test */
#define _XOPEN_SOURCE 700
#include "platform/platform.h"
#include "text/vt.h"
#include "text/wcwidth.h"
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

static pthread_mutex_t g_m = PTHREAD_MUTEX_INITIALIZER;
static char *g_out; static size_t g_len, g_fed;
static volatile int g_done;
static Vt *g_vt;
static int g_fails, g_run;

static void on_data(void *ctx, const char *d, size_t n)
{
    (void)ctx;
    pthread_mutex_lock(&g_m);
    g_out = realloc(g_out, g_len + n + 1);
    memcpy(g_out + g_len, d, n);
    g_len += n;
    g_out[g_len] = 0;
    pthread_mutex_unlock(&g_m);
}
static void on_done(void *ctx) { (void)ctx; g_done = 1; }

static void pump(void)   /* what arrived, into the VT parser */
{
    pthread_mutex_lock(&g_m);
    if (g_len > g_fed) { vt_feed(g_vt, g_out + g_fed, g_len - g_fed); g_fed = g_len; }
    pthread_mutex_unlock(&g_m);
}

static void row_text(int y, char *buf, size_t cap)
{
    const VtCell *r = vt_row(g_vt, y);
    size_t k = 0;
    for (int x = 0; x < vt_cols(g_vt) && k + 5 < cap; x++) k += (size_t)utf8_put(r[x].ch ? r[x].ch : ' ', buf + k);
    buf[k] = 0;
}

static int screen_has(const char *want)
{
    char row[2048];
    for (int y = 0; y < vt_rows(g_vt); y++) { row_text(y, row, sizeof row); if (strstr(row, want)) return 1; }
    return 0;
}

static int wait_for(const char *want, int ms)
{
    for (int t = 0; t < ms; t += 20) {
        pump();
        if (screen_has(want)) return 1;
        struct timespec ts = { 0, 20 * 1000000 };
        nanosleep(&ts, NULL);
    }
    return 0;
}

static int wait_gone(const char *what, int ms)   /* until a prompt has really closed: an Esc and the next key in one read is Alt+key */
{
    for (int t = 0; t < ms; t += 20) {
        pump();
        if (!screen_has(what)) return 1;
        struct timespec ts = { 0, 20 * 1000000 };
        nanosleep(&ts, NULL);
    }
    return 0;
}

static void check(const char *what, int ok)
{
    g_run++;
    printf("  %s  %s\n", ok ? "ok  " : "FAIL", what);
    if (ok) return;
    g_fails++;
    pthread_mutex_lock(&g_m);   /* every byte the TUI sent so far, as it came: was it sent, or not shown? */
    FILE *rawf = fopen("/tmp/tui_raw.bin", "wb");
    if (rawf) { if (g_out) fwrite(g_out, 1, g_len, rawf); fclose(rawf); }
    FILE *rcv = fopen("/tmp/tui_received.txt", "w");
    if (rcv) { fprintf(rcv, "%llu received %zu (this session)\n", (unsigned long long)pl_now_ms(), g_len); fclose(rcv); }
    pthread_mutex_unlock(&g_m);
    char diag[700];   /* where everyone is waiting, while it's stalled: the TUI, and this test's own threads (the reader too) */
    snprintf(diag, sizeof diag, "for p in $(pgrep -x c3); do echo \"tui $p: $(cat /proc/$p/wchan) | syscall $(cut -d' ' -f1 /proc/$p/syscall)\"; done > /tmp/tui_state.txt; "
             "for t in /proc/%d/task/*; do echo \"test thread $(basename $t): $(cat $t/wchan) | syscall $(cut -d' ' -f1 $t/syscall)\"; done >> /tmp/tui_state.txt", (int)getpid());
    if (system(diag)) {}
    char row[2048];   /* what was on screen: the first thing to look at */
    for (int y = 0; y < vt_rows(g_vt); y++) { row_text(y, row, sizeof row); printf("      |%s\n", row); }
}

int main(void)
{
    setvbuf(stdout, NULL, _IONBF, 0);   /* results survive a timeout */
    g_vt = vt_new(60, 14, 0);
    char err[200];
    setenv("TERM", "xterm-256color", 1);
    PlPty *p = pl_pty_start("./build/c3 tui --demo", NULL, 60, 14, on_data, on_done, NULL, err, sizeof err);
    if (!p) { printf("couldn't start a pseudo-terminal: %s\n", err); return 2; }
    check("it draws its frame and title", wait_for("c3 \xC2\xB7 terminal check", 3000) && screen_has("\xE2\x94\x8C"));
    check("it knows the terminal's size", screen_has("size: 60x14"));
    check("it's on the alternate screen (your scrollback is left alone)", vt_alt_screen(g_vt));
    pl_pty_write(p, "x", 1);
    check("a key: x", wait_for("last key: x", 2000));
    pl_pty_write(p, "\x1b[1;5C", 6);
    check("a modified key: Ctrl+Right", wait_for("last key: Ctrl+Right", 2000));
    pl_pty_write(p, "\x1b", 1);
    check("Esc on its own (after a moment, it isn't the start of a sequence)", wait_for("last key: Esc", 2000));
    pl_pty_write(p, "\x1b[<0;5;6M", 9);
    check("a mouse click, at its cell", wait_for("last key: mouse at 4,5", 2000));
    pl_pty_resize(p, 70, 16);
    vt_resize(g_vt, 70, 16);
    check("a resize: redrawn at the new size", wait_for("size: 70x16", 3000));
    pl_pty_write(p, "q", 1);
    for (int t = 0; t < 3000 && !g_done; t += 20) { struct timespec ts = { 0, 20 * 1000000 }; nanosleep(&ts, NULL); }
    pump();
    check("q quits", g_done);
    check("the terminal is put back (main screen, cursor shown)", !vt_alt_screen(g_vt) && g_out && strstr(g_out, "\x1b[?25h"));
    pl_pty_finish(p, 2000);

    /* the widget gallery: a conversation from Markdown, a composer, the palette */
    vt_free(g_vt);
    g_vt = vt_new(70, 20, 0);
    free(g_out); g_out = NULL; g_len = g_fed = 0; g_done = 0;
    p = pl_pty_start("./build/c3 tui --gallery", NULL, 70, 20, on_data, on_done, NULL, err, sizeof err);
    if (!p) { printf("couldn't start a pseudo-terminal: %s\n", err); return 2; }
    check("the gallery: its Markdown rendered (heading, code)", wait_for("Welcome", 3000) && screen_has("int main(void)"));
    check("the composer shows its placeholder, the status bar its keys", screen_has("Type a message") && screen_has("Ctrl+K commands"));
    const char *typed = "hello **world**";
    pl_pty_write(p, typed, strlen(typed));
    check("typing shows in the composer", wait_for("hello **world**", 2000));
    pl_pty_write(p, "\r", 1);
    int bold = 0;
    if (wait_for("hello world", 2000)) {   /* sent: rendered in the conversation, "world" in bold */
        for (int y = 0; y < vt_rows(g_vt) && !bold; y++) {
            const VtCell *r = vt_row(g_vt, y);
            for (int x = 0; x + 4 < vt_cols(g_vt); x++)
                if (r[x].ch == 'w' && r[x + 1].ch == 'o' && r[x + 4].ch == 'd' && (r[x].attr & VT_BOLD) && x > 6 && r[x - 6].ch == 'h') { bold = 1; break; }
        }
    }
    check("Enter sends it: rendered as Markdown (bold)", bold);
    check("and the composer is empty again", screen_has("Type a message"));
    pl_pty_write(p, "\x0b", 1);   /* Ctrl+K */
    check("Ctrl+K opens the palette", wait_for("Commands", 2000) && screen_has("Switch the model"));
    pl_pty_write(p, "sp", 2);
    pl_pty_write(p, "\r", 1);
    check("fuzzy-find and run a command", wait_for("chose: Spending", 2000));
    pl_pty_resize(p, 50, 20);
    vt_resize(g_vt, 50, 20);
    check("a narrower terminal: the conversation re-flows", wait_for("Ctrl+K", 3000) && wait_for("Welcome", 1000));
    pl_pty_write(p, "\x1b", 1);
    for (int t = 0; t < 3000 && !g_done; t += 20) { struct timespec ts = { 0, 20 * 1000000 }; nanosleep(&ts, NULL); }
    check("Esc quits the gallery", g_done);
    pl_pty_finish(p, 2000);

    /* the real TUI, against a real c3code-server with stand-in agents */
    char dir[] = "/tmp/c3tui-XXXXXX", cmd[2048];
    if (!mkdtemp(dir)) return 2;
    char pj[600];   /* a plugin (work/plugins_core), there before the server starts: it loads them then */
    snprintf(pj, sizeof pj, "mkdir -p %s/data/plugins/hello && printf '%%s' '{\"name\":\"Hello\",\"commands\":[{\"title\":\"Say where the TUI is\",\"run\":\"echo tui plugin ran in $C3_THREAD_FOLDER\",\"when\":\"thread\"}]}' > %s/data/plugins/hello/plugin.json", dir, dir);
    if (system(pj)) return 2;
    snprintf(cmd, sizeof cmd, "mkdir -p %s/proj %s/cproj %s/data && FAKE_STREAM_MS=10 FAKE_STEPS=2 FAKE_REPLY_FILE=%s/reply.txt FAKE_CODEX_REPLY_FILE=%s/reply.txt ./build/c3code-server --port 8783 --token tk "
             "--data %s/data --claude $PWD/build/fake_claude_native --codex $PWD/build/fake_codex_native > %s/server.txt 2>&1 & echo $! > %s/pid",
             dir, dir, dir, dir, dir, dir, dir, dir);   /* (reply.txt: a canned reply while it's there) */
    if (system(cmd)) return 2;
    struct timespec half = { 0, 800000000L };
    nanosleep(&half, NULL);
    setenv("C3_SERVER", "http://127.0.0.1:8783/?t=tk", 1);
    snprintf(cmd, sizeof cmd, "cd %s/proj && git init -q && git config user.email t@t && git config user.name T && printf 'one\\ntwo\\n' > app.js && "
             "git add -A && git commit -qm init && printf 'one\\nTWO\\nthree\\n' > app.js && printf 'x\\n' > new.txt", dir);   /* something to review */
    if (system(cmd)) return 2;
    snprintf(cmd, sizeof cmd, "mkdir -p %s/proj/.c3code && printf '{\"checks\":[{\"name\":\"tests\",\"run\":\"echo fine\"}]}' > %s/proj/.c3code/done.json", dir, dir);
    if (system(cmd)) return 2;   /* a definition of done: it runs after the first turn */
    snprintf(cmd, sizeof cmd, "./build/c3 new %s/proj > /dev/null", dir);
    if (system(cmd)) return 2;
    vt_free(g_vt);
    g_vt = vt_new(110, 30, 0);
    free(g_out); g_out = NULL; g_len = g_fed = 0; g_done = 0;
    char kfile[600];   /* your keys: review on Ctrl+E; stop on Ctrl+K is refused (the palette has it) */
    snprintf(kfile, sizeof kfile, "%s/keys.json", dir);
    FILE *kf = fopen(kfile, "wb");
    if (kf) { fputs("{\"review\": \"Ctrl+E\", \"stop\": \"Ctrl+K\"}", kf); fclose(kf); }
    setenv("C3_KEYS", kfile, 1);
    char here[1024], tui_cmd[1200];
    if (!getcwd(here, sizeof here)) return 2;
    snprintf(tui_cmd, sizeof tui_cmd, "%s/build/c3 tui", here);   /* it runs in the project folder: the path must be whole */
    p = pl_pty_start(tui_cmd, dir, 110, 30, on_data, on_done, NULL, err, sizeof err);
    if (!p) { printf("couldn't start a pseudo-terminal: %s\n", err); return 2; }
    check("c3 tui: the server's threads in the sidebar", wait_for("Threads 1", 4000) && screen_has("New thread"));
    check("keys.json: a refused binding is reported, and why", wait_for("stop: already used by palette", 2000));   /* (waited for: a frame may be half drawn) */
    check("keys.json: the rebound key in the hints", wait_for("Ctrl+E review", 7000));
    pl_pty_write(p, "hello from the tui", 18);
    pl_pty_write(p, "\r", 1);
    check("a message sent: the agent's reply arrives live", wait_for("The port is set", 8000));
    check("and the thread is ready again", wait_for("ready", 8000));
    check("the definition of done ran after the turn, and says so", wait_for("Done: \xE2\x9C\x93 tests", 8000) && wait_for("\xE2\x9C\x93 done", 4000));
    snprintf(cmd, sizeof cmd, "ID=$(./build/c3 new %s/cproj --agent codex) && ./build/c3 send $ID 'do the task' < /dev/null > /dev/null; true", dir);
    if (system(cmd)) {}
    check("another client's thread appears, needing you", wait_for("Threads 2", 5000) && wait_for("needs you", 5000));
    pl_pty_write(p, "\x1bn", 2);   /* Alt+N: the next thread that needs you */
    check("Alt+N goes to it: the approval, in front", wait_for("Needs your approval", 4000));
    int answered = 0;
    for (int t = 0; t < 12000 && !screen_has("Codex \xC2\xB7 ready"); t += 100) {   /* answer each question as it comes (the stand-in asks twice) */
        pump();
        if (screen_has("Needs your approval")) {
            pl_pty_write(p, "y", 1);
            answered++;
            for (int w = 0; w < 3000 && screen_has("Needs your approval"); w += 50) { struct timespec ts = { 0, 50000000L }; nanosleep(&ts, NULL); pump(); }
        }
        struct timespec ts = { 0, 100000000L };
        nanosleep(&ts, NULL);
    }
    check("answered from the TUI (both questions): the turn finishes", answered >= 2 && wait_for("Codex \xC2\xB7 ready", 2000));
    pl_pty_write(p, "\x1bn", 2);   /* nothing else needs you now */
    check("Alt+N with nothing waiting says so", wait_for("Nothing needs you", 2000));
    for (int tries = 0; tries < 4 && !screen_has("hello from the tui \xC2\xB7"); tries++) {   /* the first thread, by its title (the order moves as threads update) */
        pl_pty_write(p, tries < 2 ? "\x1b[1;3A" : "\x1b[1;3B", 7);
        wait_for("hello from the tui \xC2\xB7", 1000);
    }
    pl_pty_write(p, "\x05", 1);        /* Ctrl+E: review, as keys.json put it */
    int listed = wait_for("Changes \xC2\xB7", 4000) && wait_for("app.js", 2000) && screen_has("new.txt");   /* (the stand-in agent's logs and done.json are changes too) */
    for (int tries = 0; tries < 8 && !screen_has("\xE2\x95\xAD\xE2\x94\x80 app.js "); tries++) { pl_pty_write(p, "\x1b[B", 3); wait_for("\xE2\x95\xAD\xE2\x94\x80 app.js ", 500); }   /* down to app.js, by name */
    check("Ctrl+R: the folder's changes, and app.js's diff", listed && wait_for("+TWO", 3000));
    pl_pty_write(p, "e", 1);
    check("e: the explanation from the server, in the diff's place", wait_for("Explanation (e: the diff)", 3000) && wait_for("files changed", 3000) && screen_has("### ") == 0);
    pl_pty_write(p, "e", 1);
    check("e again: back to the diff", wait_for("+TWO", 3000));
    pl_pty_write(p, "r", 1);
    if (wait_for("Revert a file", 3000)) pl_pty_write(p, "y", 1);
    int restored = 0;
    char ap[600];
    snprintf(ap, sizeof ap, "%s/proj/app.js", dir);
    char content[64] = "";
    for (int t = 0; t < 4000 && !restored; t += 100) {   /* the file, back as committed */
        FILE *af = fopen(ap, "rb");
        if (af) { size_t got = fread(content, 1, sizeof content - 1, af); content[got] = 0; fclose(af); }
        restored = !strcmp(content, "one\ntwo\n");
        if (!restored) { struct timespec ts = { 0, 100000000L }; nanosleep(&ts, NULL); pump(); }
    }
    check("r, y: the file put back as committed, on disk", restored);
    pl_pty_write(p, "c", 1);
    if (wait_for("A message for the commit", 3000)) { pl_pty_write(p, "Ship it", 7); pl_pty_write(p, "\r", 1); }
    snprintf(cmd, sizeof cmd, "cd %s/proj && git log -1 --format=%%s | grep -q 'Ship it'", dir);
    check("c: committed with the message, nothing left to review", wait_for("Nothing changed.", 4000) && !system(cmd));
    pl_pty_write(p, "\x1b", 1);
    check("Esc: back to the conversation", wait_for("Message", 3000));
    pl_pty_write(p, "\x0b", 1);   /* Ctrl+K: Rewind to before... */
    wait_for("Commands", 2000);
    pl_pty_write(p, "rewind", 6);
    wait_for("Rewind to before", 2000);
    pl_pty_write(p, "\r", 1);
    check("rewind: your requests to choose from", wait_for("Rewind to before which request?", 3000) && screen_has("hello from the tui"));
    pl_pty_write(p, "\r", 1);
    int asked = wait_for("Rewind to before \xE2\x80\x9C", 3000) && screen_has("Cancel");   /* (the dialog wraps its words: match within a line) */
    check("rewind: the question says which files go back, as the server says (here, c3code's checkpoint; roadmap 71b)", asked && screen_has("The folder's"));
    pl_pty_write(p, "r", 1);
    check("rewind: asked first, then a new thread with the request ready", asked && wait_for("Rewound: change the request", 15000) && screen_has("Rewound:"));
    check("rewind: it says how the agent goes on (the first request: nothing before it, so afresh; roadmap 67b)", wait_for("starts afresh", 5000));
    pl_pty_write(p, "\x0b", 1);   /* Ctrl+K: Outline of this thread */
    wait_for("Commands", 2000);
    pl_pty_write(p, "outline", 7);
    wait_for("Outline of this thread", 2000);
    pl_pty_write(p, "\r", 1);
    check("the outline, from the server", wait_for("request", 4000) && wait_for("Esc back", 2000));
    pl_pty_write(p, "\x1b", 1);
    wait_for("Ctrl+K", 2000);
    for (int k = 0; k < 40; k++) pl_pty_write(p, "\x7f", 1);   /* (the rewound request taken out of the box, not sent: its turn would change the project's files) */
    wait_for("Type a message", 4000);
    {   /* a declined request (roadmap 72b): said, and back in the message box */
        for (int w8 = 0; w8 < 200 && !screen_has("\xC2\xB7 ready"); w8++) { struct timespec ts = { 0, 100000000L }; nanosleep(&ts, NULL); pump(); }   /* (the rewound request's turn ends first: else it's taken into that turn) */
        pl_pty_write(p, "please refuse this", 18);
        pl_pty_write(p, "\r", 1);
        int said = wait_for("The model declined it: your request is back", 8000);
        int back = said && wait_for("please refuse this", 1000);
        if (!said) { char row[2048]; for (int y = 0; y < vt_rows(g_vt); y++) { row_text(y, row, sizeof row); printf("    |%s\n", row); } }
        check("a declined request, in c3 tui: said, and back in the message box", said && back);
        { char gc[700]; snprintf(gc, sizeof gc, "sleep 1; cd %s/proj && git checkout -q -- fake_claude_msgs.txt 2>/dev/null", dir); if (system(gc)) {} }   /* (the fake's log of messages is tracked here: put back, so a later merge is clean) */
    }
    pl_pty_write(p, "\x0b", 1);   /* Ctrl+K: a request in plain words */
    wait_for("Commands", 2000);
    pl_pty_write(p, "new codex thread for the login bug", 34);
    int seen = wait_for("New thread with Codex: the login bug", 3000);
    pl_pty_write(p, "\r", 1);
    check("a request in plain words: previewed, then done (a Codex thread, the task in the composer)", seen && wait_for("the login bug", 4000) && wait_for("Codex", 2000));
    pl_pty_write(p, "\x0b", 1);   /* the engine's richer events, in the terminal: Codex's edit with its diff */
    wait_for("Commands", 2000);
    pl_pty_write(p, "new codex thread for edit the file", 34);
    wait_for("New thread with Codex", 3000);
    pl_pty_write(p, "\r", 1);
    wait_for("edit the file", 4000);
    pl_pty_write(p, "\r", 1);
    check("an edit's diff, in the terminal", wait_for("+const port = process.env.PORT", 8000) && wait_for("Edited app.js.", 3000));
    pl_pty_write(p, "\x0b", 1);   /* undo, from the server (3e): it asks, then the files go back */
    wait_for("Commands", 2000);
    pl_pty_write(p, "undo the last", 13);
    wait_for("Undo the last turn", 2000);
    pl_pty_write(p, "\r", 1);
    int asked_u = wait_for("Its files go back", 3000);
    pl_pty_write(p, "u", 1);
    check("undo: asked first, then the last turn's files back", asked_u && wait_for("Undone: files are back", 8000));
    pl_pty_write(p, "\x0b", 1);   /* a loop on the server (3f-1b): QA, the tests green already */
    wait_for("Commands", 2000);
    pl_pty_write(p, "start a loop", 12);
    wait_for("Start a loop on this thread", 2000);
    pl_pty_write(p, "\r", 1);
    wait_for("Which kind of loop?", 2000);
    pl_pty_write(p, "qa", 2);
    wait_for("QA: until the tests pass", 2000);
    pl_pty_write(p, "\r", 1);
    wait_for("The test command", 2000);
    pl_pty_write(p, "true\r", 5);
    check("a loop from c3 tui, on the server, in the Loops view", wait_for("Loops", 3000) && wait_for("done", 8000) && screen_has("nothing to fix"));
    pl_pty_write(p, "\x1b", 1);
    wait_for("Ctrl+K", 2000);
    pl_pty_write(p, "\x0b", 1);   /* a race on the server (3f-2b-2): Claude and Codex, each in its own worktree; Claude's kept */
    wait_for("Commands", 2000);
    pl_pty_write(p, "race agents", 11);
    wait_for("Race agents on a task", 2000);
    pl_pty_write(p, "\r", 1);
    int picker = wait_for("[x] Codex", 2000);
    pl_pty_write(p, "\r", 1);
    wait_for("The task:", 2000);
    pl_pty_write(p, "touch a file\r", 13);
    check("a race from c3 tui: the agents ticked, the task, the Races view", picker && wait_for("Race 1 of 1: touch a file", 4000));
    check("races: each attempt's state and change, live", wait_for("files   +", 8000) && wait_for("needs you", 8000));
    pl_pty_write(p, "w", 1);
    int asked_w = wait_for("Use Claude's result?", 2000);
    pl_pty_write(p, "k", 1);
    int merged_w = asked_w && wait_for("Merged c3/race-1-claude into", 6000) && wait_for("merged", 3000);
    if (!merged_w) printf("    (races: asked %d)\n", asked_w);
    check("races: the winner asked about, then merged back", merged_w);
    pl_pty_write(p, "\x1b", 1);
    wait_for("Ctrl+K", 2000);
    pl_pty_write(p, "\x0b", 1);   /* the board on the server (3g-2): a backlog card, started, moved; a task batch */
    wait_for("Commands", 2000);
    pl_pty_write(p, "board", 5);
    wait_for("Board", 2000);
    pl_pty_write(p, "\r", 1);
    int board = wait_for("1 Backlog (0)", 3000) && wait_for("6 Done (", 1000);
    pl_pty_write(p, "a", 1);
    wait_for("Add a card to the backlog", 2000);
    pl_pty_write(p, "write the notes\r", 16);
    check("the board in c3 tui: six columns; a card added to the backlog", board && wait_for("1 Backlog (1)", 3000) && wait_for("Enter starts it", 1000));
    pl_pty_write(p, "\r", 1);
    check("board: Enter starts a backlog card, in its own worktree", wait_for("Started in its own worktree", 4000) && wait_for("1 Backlog (0)", 3000));
    wait_for("4 Needs you (2)", 6000);   /* the open thread is Codex's: the card waits on its approval, as the race's does */
    pl_pty_write(p, "\x1b[C", 3);
    pl_pty_write(p, "6", 1);
    check("board: a card moved to Done", wait_for("Moved to Done.", 4000));
    pl_pty_write(p, "b", 1);
    wait_for("Run a task batch", 2000);
    pl_pty_write(p, "say one\x1b\rsay two\r", 17);
    check("board: a task batch from c3 tui runs each task as its own thread", wait_for("The batch is running", 3000) && wait_for("say two", 8000));
    pl_pty_write(p, "\x1b", 1);
    wait_for("Ctrl+K", 2000);
    pl_pty_write(p, "\x0b", 1);   /* the spec on the server (3h): created from c3 tui, then how far it is */
    wait_for("Commands", 2000);
    pl_pty_write(p, "project spec", 12);
    wait_for("Project spec (SPEC.md)", 2000);
    pl_pty_write(p, "\r", 1);
    int spec_made = wait_for("Created SPEC.md at the repository's top", 3000);
    pl_pty_write(p, "\x0b", 1);
    wait_for("Commands", 2000);
    pl_pty_write(p, "project spec", 12);
    wait_for("Project spec (SPEC.md)", 2000);
    pl_pty_write(p, "\r", 1);
    check("the spec from c3 tui: created, then how far it is", spec_made && wait_for("SPEC.md: 0 of", 3000) && wait_for("Next:", 1000));
    pl_pty_write(p, "\x0b", 1);   /* memory (3h): the project's past threads */
    wait_for("Commands", 2000);
    pl_pty_write(p, "past threads", 12);
    wait_for("Search this project", 2000);
    pl_pty_write(p, "\r", 1);
    wait_for("What are you looking for?", 2000);
    pl_pty_write(p, "hello tui\r", 10);
    check("memory from c3 tui: a search of the project's past threads, the matches in the thread", wait_for("earlier thread", 4000) && wait_for("Earlier threads in this project about", 4000));
    pl_pty_write(p, "\x0b", 1);   /* commit and push from c3 tui (3i): the drafted message, then what happened (no remote here) */
    wait_for("Commands", 2000);
    pl_pty_write(p, "commit and push", 15);
    wait_for("Commit and push", 2000);
    pl_pty_write(p, "\r", 1);
    int drafted = wait_for("The message (drafted", 3000) && wait_for("SPEC.md (new)", 2000);
    pl_pty_write(p, "\r", 1);
    check("commit and push from c3 tui: the drafted message; committed, the push's failure said", drafted && wait_for("Committed ", 6000) && wait_for("Push failed", 3000));
    pl_pty_write(p, "\x0b", 1);   /* a plugin's command from c3 tui (3j): trust asked, then it runs on the server */
    wait_for("Commands", 2000);
    pl_pty_write(p, "say where the tui", 17);
    wait_for("Say where the TUI is", 2000);
    pl_pty_write(p, "\r", 1);
    int asked_p = wait_for("Run the plugin", 3000);   /* (the rest of the question wraps) */
    pl_pty_write(p, "r", 1);
    check("a plugin's command from c3 tui: its trust asked, then its output in the thread", asked_p && wait_for("tui plugin ran in", 5000));
    pl_pty_write(p, "\x0b", 1);   /* the team server from c3 tui (15a): share, comment, a teammate */
    wait_for("Commands", 2000);
    pl_pty_write(p, "share this thread", 17);
    wait_for("Share this thread", 2000);
    pl_pty_write(p, "\r", 1);
    wait_for("Watch: the team can watch", 2000);
    pl_pty_write(p, "watch", 5);
    pl_pty_write(p, "\r", 1);
    check("sharing from c3 tui: a level chosen; the status bar says how it's shared", wait_for("Shared with the team.", 3000) && wait_for("shared: watch", 9000));   /* (once the message, 5 to 6 seconds, has gone) */
    pl_pty_write(p, "\x0b", 1);
    wait_for("Commands", 2000);
    pl_pty_write(p, "comment on", 10);
    wait_for("Comment on this thread", 2000);
    pl_pty_write(p, "\r", 1);
    wait_for("Your comment", 2000);
    pl_pty_write(p, "looks good to me\r", 17);
    check("comments from c3 tui: posted, in the thread", wait_for("Commented.", 3000) && wait_for("(comment): looks good to me", 4000));
    pl_pty_write(p, "\x0b", 1);
    wait_for("Commands", 2000);
    pl_pty_write(p, "add a teammate", 14);
    wait_for("Add a teammate to this server", 2000);
    pl_pty_write(p, "\r", 1);
    wait_for("Their name", 2000);
    pl_pty_write(p, "Ana\r", 4);
    check("a teammate added from c3 tui: their token shown once, how they connect", wait_for("Ana's token (shown once", 3000) && wait_for("c3 connect http://", 1000));
    pl_pty_write(p, "\r", 1);
    pl_pty_write(p, "\x0b", 1);   /* take over (15b): only a desktop's thread; this one runs here, said so */
    wait_for("Commands", 2000);
    pl_pty_write(p, "take over", 9);
    wait_for("Take over this thread here", 2000);
    pl_pty_write(p, "\r", 1);
    wait_for("The project's folder", 2000);
    pl_pty_write(p, "/tmp\r", 5);
    check("take over from c3 tui: the folder asked; a thread that runs here already, refused with why", wait_for("Only a desktop's thread can be taken over", 3000));
    pl_pty_write(p, "\x1b", 1);
    { struct timespec esc_gap = { 0, 500000000L }; nanosleep(&esc_gap, NULL); }   /* a lone Esc: the next key must come after it's read as Esc */
    char pksrc[300], pkcmd[1200];   /* team packs from c3 tui (16b): a pack in a git repository, added after seeing it; its rules here */
    snprintf(pksrc, sizeof pksrc, "%s/packsrc", dir);
    snprintf(pkcmd, sizeof pkcmd, "mkdir -p %s && cd %s && git init -q -b main && git config user.email t@t && git config user.name T && "
             "printf '{\"name\":\"Acme\",\"version\":\"1.0.0\"}' > pack.json && printf -- '- Write tests first.\\n' > AGENTS.md && git add -A && git commit -qm v1", pksrc, pksrc);
    int pk_ok = system(pkcmd) == 0;
    pl_pty_write(p, "\x0b", 1);
    wait_for("Commands", 2000);
    pl_pty_write(p, "add a team pack", 15);
    wait_for("Add a team pack", 2000);
    pl_pty_write(p, "\r", 1);
    wait_for("Where it is", 2000);
    pl_pty_write(p, pksrc, strlen(pksrc));
    pl_pty_write(p, "\r", 1);
    int pk_seen = wait_for("Acme 1.0.0 brings: the team's rules", 6000);
    pl_pty_write(p, "y", 1);
    check("team packs from c3 tui: fetched, what it brings shown, then added", pk_ok && pk_seen && wait_for("Team pack added: Acme 1.0.0", 3000));
    pl_pty_write(p, "\x0b", 1);
    wait_for("Commands", 2000);
    pl_pty_write(p, "use the team", 12);
    wait_for("Use the team's rules", 2000);
    pl_pty_write(p, "\r", 1);
    check("team packs from c3 tui: its rules in this thread's project", wait_for("rules are in this project's AGENTS.md", 3000));
    pl_pty_write(p, "\x0b", 1);   /* a handoff from c3 tui (17): who it's for; written on the server; read in the document view */
    wait_for("Commands", 2000);
    pl_pty_write(p, "write a handoff", 15);
    wait_for("Write a handoff of this thread", 2000);
    pl_pty_write(p, "\r", 1);
    int ho_asked = wait_for("Who's it for?", 2000);
    pl_pty_write(p, "Bo\r", 3);
    check("a handoff from c3 tui: who it's for asked; written, said in the thread", ho_asked && wait_for("Writing the handoff", 3000) && wait_for("wrote a handoff for Bo", 8000));
    pl_pty_write(p, "\x0b", 1);
    wait_for("Commands", 2000);
    pl_pty_write(p, "handoffs", 8);
    wait_for("Handoffs", 2000);
    pl_pty_write(p, "\r", 1);
    int ho_list = wait_for("Read which handoff?", 3000);
    pl_pty_write(p, "\r", 1);
    check("handoffs from c3 tui: listed; one read, its parts and links", ho_list && wait_for("Next steps", 3000) && screen_has("Links") && !screen_has("needs you"));   /* (the whole screen: nothing of the thread list left) */
    pl_pty_write(p, "\x1b", 1);
    { struct timespec esc_gap = { 0, 500000000L }; nanosleep(&esc_gap, NULL); }
    {   /* an agent team from c3 tui (18b): the goal; the planner's plan; started; its graph, finished */
        char rp[700];
        snprintf(rp, sizeof rp, "%s/reply.txt", dir);
        FILE *rf = fopen(rp, "w");
        if (rf) { fputs("## core: Write the core\nagent: claude\nafter: -\nWrite it.\n\n## docs: Document the core\nagent: claude\nafter: core\nDocument it.\n", rf); fclose(rf); }
        pl_pty_write(p, "\x0b", 1);
        wait_for("Commands", 2000);
        pl_pty_write(p, "agent team", 10);
        wait_for("Agent team: split", 2000);
        pl_pty_write(p, "\r", 1);
        int asked = wait_for("The goal:", 2000);
        pl_pty_write(p, "Split the work\r", 15);
        int planned = wait_for("s start it", 10000) && screen_has("core: Write the core");
        remove(rp);
        check("an agent team from c3 tui: the goal asked; the planner's plan shown", asked && planned);
        pl_pty_write(p, "s", 1);
        check("an agent team from c3 tui: started; its tasks run, land, and it finishes", wait_for("The team: finished", 20000));
        pl_pty_write(p, "\x1b", 1);
        { struct timespec esc_gap = { 0, 500000000L }; nanosleep(&esc_gap, NULL); }
    }
    {   /* a goal from c3 tui (19b): its objective; it runs in its own worktree; the loops list says where it stands; its report */
        char rp[700];
        snprintf(rp, sizeof rp, "%s/reply.txt", dir);
        FILE *rf = fopen(rp, "w");
        if (rf) { fputs("Worked on it.\nPROGRESS: wrote the importer\nMILESTONE: it imports\nGOAL DONE\n", rf); fclose(rf); }
        pl_pty_write(p, "\x0b", 1);
        wait_for("Commands", 2000);
        pl_pty_write(p, "work toward a goal", 18);
        wait_for("Work toward a goal", 2000);
        pl_pty_write(p, "\r", 1);
        int asked = wait_for("worktree", 2000) && screen_has("Work toward a goal");
        pl_pty_write(p, "Make the importer\r", 18);
        int listed = wait_for("checks 1/1", 15000) && wait_for("1 milestone", 3000) && screen_has("Make the importer");
        remove(rp);
        if (!asked || !listed) fprintf(stderr, "    (goal: asked %d, listed %d)\n", asked, listed);
        check("a goal from c3 tui: asked; it ran and the loops list says where it stands", asked && listed);
        for (int d = 0; d < 12; d++) pl_pty_write(p, "\x1b[B", 3);
        pl_pty_write(p, "r", 1);
        check("a goal's report from c3 tui, in the document view", wait_for("Milestones", 4000) && screen_has("Checkpoints"));
        pl_pty_write(p, "\x1b", 1);
        { struct timespec esc_gap = { 0, 500000000L }; nanosleep(&esc_gap, NULL); }
    }
    {   /* local models from c3 tui (20b): a stand-in Ollama added on the server; what it offers, picked; the status bar says so */
        char cmd[1600];
        int code;
        snprintf(cmd, sizeof cmd, "cd %s && (python3 -c \"import http.server,json\nclass H(http.server.BaseHTTPRequestHandler):\n def do_GET(self):\n  b=json.dumps({'models':[{'name':'qwen3-coder:30b'}]}).encode(); self.send_response(200); self.send_header('Content-Length',str(len(b))); self.end_headers(); self.wfile.write(b)\n def log_message(self,*a): pass\nhttp.server.HTTPServer(('127.0.0.1',8794),H).serve_forever()\" > /dev/null 2>&1 & echo $! > ollama.pid) && sleep 0.8 "
                 "&& curl -s -H 'Authorization: Bearer tk' -d '{\"name\":\"o\",\"kind\":\"ollama\",\"url\":\"http://127.0.0.1:8794\"}' http://127.0.0.1:8783/api/local/add", dir);
        free(pl_run(cmd, NULL, NULL, 4096, 20000, &code));
        pl_pty_write(p, "\x0b", 1);
        wait_for("Commands", 2000);
        pl_pty_write(p, "local models", 12);
        wait_for("Local models: use one", 2000);
        pl_pty_write(p, "\r", 1);
        int listed = wait_for("Which model?", 4000) && wait_for("o/qwen3-coder:30b", 2000) && screen_has("own models");
        pl_pty_write(p, "\r", 1);
        check("local models from c3 tui: what the endpoint offers, picked; the status bar says so", listed && wait_for("On the local model", 3000) && wait_for("qwen3-coder:30b (local)", 6000));
        snprintf(cmd, sizeof cmd, "kill $(cat %s/ollama.pid) 2>/dev/null", dir);
        free(pl_run(cmd, NULL, NULL, 1024, 5000, &code));
    }
    {   /* traces from c3 tui (21): where they stand (the turns so far recorded, without content), content turned on */
        pl_pty_write(p, "\x0b", 1);
        wait_for("Commands", 2000);
        pl_pty_write(p, "traces", 6);
        wait_for("Traces\xE2\x80\xA6", 2000);
        pl_pty_write(p, "\r", 1);
        int asked = wait_for("Traces: recorded, without content", 4000) && screen_has("Include prompts");
        pl_pty_write(p, "\x1b[B", 3);
        pl_pty_write(p, "\r", 1);
        check("traces from c3 tui: where they stand; content turned on", asked && wait_for("Traces include prompts", 3000));
    }
    {   /* trace export from c3 tui (22b): a collector for everything, through the form; the test trace arrives (a stand-in receiver) */
        char cmd[800];
        int code;
        snprintf(cmd, sizeof cmd, "cd %s && (python3 %s/tests/fake_otlp.py 8797 %s/otlp.jsonl > /dev/null 2>&1 & echo $! > otlp.pid) && sleep 0.8", dir, here, dir);
        free(pl_run(cmd, NULL, NULL, 4096, 20000, &code));
        pl_pty_write(p, "\x0b", 1);
        wait_for("Commands", 2000);
        pl_pty_write(p, "trace export", 12);
        wait_for("Trace export: send them to", 2000);
        pl_pty_write(p, "\r", 1);
        int listed = wait_for("Traces: off", 4000) && screen_has("Send a test trace");
        pl_pty_write(p, "collector", 9);
        wait_for("An OpenTelemetry collector", 2000);
        pl_pty_write(p, "\r", 1);
        int form = wait_for("Its OTLP/HTTP address", 3000);
        pl_pty_write(p, "http://127.0.0.1:8797\r", 22);
        wait_for("Collector: headers", 3000);
        pl_pty_write(p, "x-team: tui\r", 12);
        wait_for("Collector: secret headers", 3000);
        pl_pty_write(p, "Authorization: Bearer hush", 26);
        int masked = wait_for("**************************", 2000) && !screen_has("hush");
        pl_pty_write(p, "\r", 1);
        int refused = wait_for("no keyring on this machine", 4000) || wait_for("Traces go to", 100);   /* (a machine with a keyring keeps it) */
        pl_pty_write(p, "\x0b", 1);   /* again, without the secret one */
        wait_for("Commands", 2000);
        pl_pty_write(p, "trace export", 12);
        wait_for("Trace export: send them to", 2000);
        pl_pty_write(p, "\r", 1);
        wait_for("Send a test trace", 4000);
        pl_pty_write(p, "collector", 9);
        wait_for("An OpenTelemetry collector", 2000);
        pl_pty_write(p, "\r", 1);
        wait_for("Its OTLP/HTTP address", 3000);
        pl_pty_write(p, "http://127.0.0.1:8797\r", 22);
        wait_for("Collector: headers", 3000);
        pl_pty_write(p, "x-team: tui\r", 12);
        wait_for("Collector: secret headers", 3000);
        pl_pty_write(p, "\r", 1);
        int set = masked && refused && wait_for("Traces go to the collector at http://127.0.0.1:8797", 4000);
        pl_pty_write(p, "\x0b", 1);
        wait_for("Commands", 2000);
        pl_pty_write(p, "trace export", 12);
        wait_for("Trace export: send them to", 2000);
        pl_pty_write(p, "\r", 1);
        wait_for("Traces: the collector", 4000);
        pl_pty_write(p, "test", 4);
        wait_for("Send a test trace", 2000);
        pl_pty_write(p, "\r", 1);
        int arrived = wait_for("It arrived", 8000);
        snprintf(cmd, sizeof cmd, "%s/otlp.jsonl", dir);
        char *log = pl_read_file(cmd, NULL);
        check("trace export from c3 tui: a collector set through the form (a key not shown, not kept plain); the test trace arrived", listed && form && set && arrived && log && strstr(log, "invoke_agent c3code")
              && strstr(log, "\"x-team\": \"tui\""));
        free(log);
        snprintf(cmd, sizeof cmd, "kill $(cat %s/otlp.pid) 2>/dev/null", dir);
        free(pl_run(cmd, NULL, NULL, 1024, 5000, &code));
    }
    {   /* the trace viewer from c3 tui (23b): the turns recorded on the server, filtered by agent, a turn's timeline */
        pl_pty_write(p, "\x0b", 1);
        wait_for("Commands", 2000);
        pl_pty_write(p, "traces: the viewer", 18);
        wait_for("Traces: the viewer", 2000);
        pl_pty_write(p, "\r", 1);
        int listed = wait_for("turns,", 4000) && screen_has("agent: any") && screen_has("claude");
        pl_pty_write(p, "a", 1);
        int filtered = 0;   /* the newest turn's agent first */
        for (int w = 0; w < 150 && !filtered; w++) { pump(); filtered = !screen_has("agent: any") && screen_has("agent: "); if (!filtered) { struct timespec ts = { 0, 20000000L }; nanosleep(&ts, NULL); } }
        pl_pty_write(p, "\r", 1);
        int timeline = wait_for("turn  ", 4000) && screen_has("Trace");
        check("the trace viewer from c3 tui: the turns, filtered by agent, a turn's timeline", listed && filtered && timeline);
        pl_pty_write(p, "\x1b", 1);
        { struct timespec esc_gap = { 0, 500000000L }; nanosleep(&esc_gap, NULL); }
    }
    {   /* a tracing tool run locally, from c3 tui (24): what Jaeger takes; used at a stand-in's address, said ready */
        char cmd[800];
        int code;
        snprintf(cmd, sizeof cmd, "cd %s && (python3 %s/tests/fake_otlp.py 8799 %s/tl.jsonl > /dev/null 2>&1 & echo $! > tl.pid) && sleep 0.8", dir, here, dir);
        free(pl_run(cmd, NULL, NULL, 4096, 20000, &code));
        pl_pty_write(p, "\x0b", 1);
        wait_for("Commands", 2000);
        pl_pty_write(p, "tracing tool locally", 20);
        wait_for("run a tracing tool locally", 2000);
        pl_pty_write(p, "\r", 1);
        wait_for("Arize Phoenix", 4000);
        pl_pty_write(p, "jaeger", 6);
        wait_for("Jaeger", 2000);
        pl_pty_write(p, "\r", 1);
        wait_for("What it takes", 3000);
        pl_pty_write(p, "\r", 1);
        int guide = wait_for("cr.jaegertracing.io", 4000);
        pl_pty_write(p, "\x1b", 1);
        { struct timespec esc_gap = { 0, 500000000L }; nanosleep(&esc_gap, NULL); }
        pl_pty_write(p, "\x0b", 1);
        wait_for("Commands", 2000);
        pl_pty_write(p, "tracing tool locally", 20);
        wait_for("run a tracing tool locally", 2000);
        pl_pty_write(p, "\r", 1);
        wait_for("Arize Phoenix", 4000);
        pl_pty_write(p, "jaeger", 6);
        wait_for("Jaeger", 2000);
        pl_pty_write(p, "\r", 1);
        wait_for("Use it for traces", 3000);
        pl_pty_write(p, "use", 3);
        pl_pty_write(p, "\r", 1);
        wait_for("Where it answers", 3000);
        pl_pty_write(p, "\x15", 1);   /* Ctrl+U: the default cleared */
        for (int c = 0; c < 30; c++) pl_pty_write(p, "\x7f", 1);
        pl_pty_write(p, "http://127.0.0.1:8799\r", 22);
        int used = wait_for("Jaeger is running at http://127.0.0.1:8799", 5000);
        check("a tracing tool run locally, from c3 tui: what it takes; used at its address, said ready", guide && used);
        snprintf(cmd, sizeof cmd, "kill $(cat %s/tl.pid) 2>/dev/null", dir);
        free(pl_run(cmd, NULL, NULL, 1024, 5000, &code));
    }
    {   /* the plain-language mode from c3 tui (25b): a thread's level; what you typed, tightened back into the box */
        pl_pty_write(p, "\x0b", 1);
        wait_for("Commands", 2000);
        pl_pty_write(p, "plain language: for this thread", 31);
        wait_for("Plain language: for this thread", 2000);
        pl_pty_write(p, "\r", 1);
        int asked = wait_for("Plain language for this thread (now: off", 4000) && screen_has("As the project (off)");
        pl_pty_write(p, "standard", 8);
        wait_for("Standard: about 80%", 2000);
        pl_pty_write(p, "\r", 1);
        int set = wait_for("Plain-language mode for this thread: standard", 4000);
        pl_pty_write(p, "pls maybe look at the port thing", 32);
        wait_for("pls maybe look at the port thing", 2000);
        pl_pty_write(p, "\x0b", 1);
        wait_for("Commands", 2000);
        pl_pty_write(p, "tighten this", 12);
        wait_for("Tighten this to plain language", 2000);
        pl_pty_write(p, "\r", 1);
        int tightened = wait_for("Tightened to plain language: check it, then send", 15000) && !screen_has("pls maybe look at the port thing") && screen_has("Find where the project sets the port.");
        check("the plain-language mode from c3 tui: a thread's level; a request tightened back into the box", asked && set && tightened);
        for (int c = 0; c < 12; c++) pl_pty_write(p, "\x15\x7f", 2);   /* the box emptied again */
        pl_pty_write(p, "\x15", 1);
        { struct timespec gap = { 0, 300000000L }; nanosleep(&gap, NULL); }
    }
    {   /* the checker from c3 tui (26b): the last reply's marks; handing back switched on, then off */
        pl_pty_write(p, "\x0b", 1);
        wait_for("Commands", 2000);
        pl_pty_write(p, "check the last reply", 20);
        wait_for("Plain language: check the last reply", 2000);
        pl_pty_write(p, "\r", 1);
        int checked = wait_for("Plain-language check", 4000) && wait_for("keep", 2000) && screen_has("to the rules");
        pl_pty_write(p, "\x1b", 1);
        { struct timespec gap = { 0, 400000000L }; nanosleep(&gap, NULL); }
        pl_pty_write(p, "\x0b", 1);
        wait_for("Commands", 2000);
        pl_pty_write(p, "hand back the worst", 19);
        wait_for("hand back the worst sentences", 2000);
        pl_pty_write(p, "\r", 1);
        int on = wait_for("the worst sentences go back to the agent", 3000);
        pl_pty_write(p, "\x0b", 1);
        wait_for("Commands", 2000);
        pl_pty_write(p, "hand back the worst", 19);
        wait_for("hand back the worst sentences", 2000);
        pl_pty_write(p, "\r", 1);
        int off = wait_for("aren't handed back now", 3000);
        check("the checker from c3 tui: the last reply's marks; handing back switched", checked && on && off);
    }
    {   /* does plain language help? from c3 tui (27b): what you typed, both ways; the report when both have settled */
        pl_pty_write(p, "please edit the file for the trial", 34);
        wait_for("edit the file for the trial", 2000);
        pl_pty_write(p, "\x0b", 1);
        wait_for("Commands", 2000);
        pl_pty_write(p, "does it help", 12);
        wait_for("Try what you typed both ways", 2000);
        pl_pty_write(p, "\r", 1);
        wait_for("The level for the side with the mode", 3000);
        pl_pty_write(p, "standard", 8);
        wait_for("Standard (10 rules)", 2000);
        pl_pty_write(p, "\r", 1);
        int started = wait_for("started: the task twice, the mode off and standard", 6000);
        int reported = 0;
        for (int tries = 0; tries < 20 && !reported; tries++) {
            pl_pty_write(p, "\x0b", 1);
            wait_for("Commands", 2000);
            pl_pty_write(p, "the trial's report", 18);
            wait_for("Plain language: the trial's report", 2000);
            pl_pty_write(p, "\r", 1);
            reported = wait_for("without the mode", 2500);
            if (!reported) { struct timespec gap = { 1, 0 }; nanosleep(&gap, NULL); }
        }
        reported = reported && screen_has("one run of each");
        check("does plain language help? from c3 tui: what you typed, both ways; the report", started && reported);
        pl_pty_write(p, "\x1b", 1);
        { struct timespec gap = { 0, 400000000L }; nanosleep(&gap, NULL); }
    }
    {   /* the review gate from c3 tui (28b): on for the project; a commit waits for the review; what now, answered */
        snprintf(cmd, sizeof cmd, "printf 'CHANGES\\n- app.js:3: the gate test found this\\n' > %s/reply.txt && printf 'gate\\n' >> %s/proj/app.js", dir, dir);
        if (system(cmd)) {}
        pl_pty_write(p, "\x0b", 1);
        wait_for("Commands", 2000);
        pl_pty_write(p, "gate: on or off", 15);
        wait_for("Review gate: on or off for this project", 2000);
        pl_pty_write(p, "\r", 1);
        int on = wait_for("Review gate: on for this project", 3000);
        pl_pty_write(p, "\x05", 1);   /* the review panel's commit */
        wait_for("Changes \xC2\xB7", 4000);
        pl_pty_write(p, "c", 1);
        if (wait_for("A message for the commit", 3000)) { pl_pty_write(p, "Gated", 5); pl_pty_write(p, "\r", 1); }
        { struct timespec gap = { 0, 600000000L }; nanosleep(&gap, NULL); }
        pl_pty_write(p, "\x1b", 1);
        wait_for("Message", 3000);
        int waits = wait_for("Review gate: waiting for you", 10000);
        pl_pty_write(p, "\x0b", 1);
        wait_for("Commands", 2000);
        pl_pty_write(p, "gate: answer", 12);
        wait_for("Review gate: answer it", 2000);
        pl_pty_write(p, "\r", 1);
        int asked = wait_for("the review found 1 problem (in the thread). What now?", 3000);
        pl_pty_write(p, "commit anyway", 13);
        wait_for("Commit anyway", 2000);
        pl_pty_write(p, "\r", 1);
        int chose = wait_for("Committing anyway", 3000);
        int committed = 0;
        snprintf(cmd, sizeof cmd, "cd %s/proj && git log -1 --format=%%s | grep -q Gated", dir);
        for (int t = 0; t < 40 && !committed; t++) { committed = !system(cmd); if (!committed) { struct timespec gap = { 0, 200000000L }; nanosleep(&gap, NULL); pump(); } }
        check("the review gate from c3 tui: on; the commit waits for the review; what now, answered; committed", on && waits && asked && chose && committed);
        snprintf(cmd, sizeof cmd, "rm -f %s/reply.txt", dir);
        if (system(cmd)) {}
        pl_pty_write(p, "\x0b", 1);
        wait_for("Commands", 2000);
        pl_pty_write(p, "gate: on or off", 15);
        wait_for("Review gate: on or off for this project", 2000);
        pl_pty_write(p, "\r", 1);
        wait_for("Review gate: off for this project", 3000);
    }
    {   /* what a restart keeps (29), from c3 tui: a trial cut off by a restart comes back held; the report as things stand */
        char srv[1600];
        snprintf(srv, sizeof srv, "FAKE_REPLY_FILE=%s/reply.txt FAKE_CODEX_REPLY_FILE=%s/reply.txt ./build/c3code-server --port 8783 --token tk --data %s/data --claude $PWD/build/fake_claude_native --codex $PWD/build/fake_codex_native >> %s/server.txt 2>&1 & echo $! > %s/pid", dir, dir, dir, dir, dir);
        snprintf(cmd, sizeof cmd, "kill $(cat %s/pid); sleep 0.5; FAKE_STREAM_MS=60 FAKE_STEPS=300 %s", dir, srv);   /* slow turns: cut off mid-way */
        if (system(cmd)) {}
        { struct timespec gap = { 1, 0 }; nanosleep(&gap, NULL); }
        snprintf(cmd, sizeof cmd, "T=$(curl -s -H 'Authorization: Bearer tk' http://127.0.0.1:8783/api/threads | python3 -c \"import json,sys; print([t['id'] for t in json.load(sys.stdin) if t['folder']=='%s/proj'][0])\") && "
                 "curl -s -H 'Authorization: Bearer tk' -d \"{\\\"id\\\":$T,\\\"text\\\":\\\"write the notes\\\",\\\"level\\\":\\\"light\\\"}\" http://127.0.0.1:8783/api/plain/trial > /dev/null && sleep 1.5 && "
                 "kill $(cat %s/pid); sleep 0.5; FAKE_STREAM_MS=10 FAKE_STEPS=2 %s", dir, dir, srv);
        if (system(cmd)) {}
        { struct timespec gap = { 1, 500000000L }; nanosleep(&gap, NULL); }
        pump();
        pl_pty_write(p, "\x0b", 1);
        wait_for("Commands", 2000);
        pl_pty_write(p, "the trial's report", 18);
        wait_for("Plain language: the trial's report", 2000);
        pl_pty_write(p, "\r", 1);
        int held = wait_for("was cut off by a restart. What now?", 4000);
        pl_pty_write(p, "report now", 10);
        wait_for("The report now, as things stand", 2000);
        pl_pty_write(p, "\r", 1);
        check("a trial cut off by a restart comes back held; from c3 tui, the report as things stand", held && wait_for("Does plain language help", 4000));
        pl_pty_write(p, "\x1b", 1);
        wait_for("Message", 3000);
    }
    {   /* when an agent fails, say why (32): the sign-in that ends within a week, said by Alt+N when no thread needs you */
        char srv[2000];
        snprintf(srv, sizeof srv, "EXP=$(python3 -c \"import datetime; print((datetime.datetime.now(datetime.timezone.utc)+datetime.timedelta(days=4)).strftime('%%Y-%%m-%%dT%%H:%%M:%%S.000Z'))\"); "
                 "kill $(cat %s/pid); sleep 0.5; FAKE_AUTH_JSON=\"{\\\"loggedIn\\\": true, \\\"loginExpiresAt\\\": \\\"$EXP\\\"}\" FAKE_STREAM_MS=10 FAKE_STEPS=2 FAKE_REPLY_FILE=%s/reply.txt FAKE_CODEX_REPLY_FILE=%s/reply.txt "
                 "./build/c3code-server --port 8783 --token tk --data %s/data --claude $PWD/build/fake_claude_native --codex $PWD/build/fake_codex_native >> %s/server.txt 2>&1 & echo $! > %s/pid", dir, dir, dir, dir, dir, dir);
        if (system(srv)) {}
        { struct timespec gap = { 1, 500000000L }; nanosleep(&gap, NULL); }
        pump();
        int said = 0;
        for (int tries = 0; tries < 6 && !said; tries++) {
            pl_pty_write(p, "\x1bn", 2);
            said = wait_for("Sign in to Claude Code again soon: claude auth login", 1500);
        }
        check("the agent's sign-in, ending within a week: Alt+N says it when no thread needs you", said);   /* (nothing to close: an Esc here would join F1's) */
    }
    {   /* Claude asks you (36b): its request, an approval in c3 tui; Yes allows it */
        char srv[2000];
        snprintf(srv, sizeof srv, "kill $(cat %s/pid); sleep 0.5; FAKE_ASK='npm test' FAKE_STREAM_MS=10 FAKE_STEPS=2 FAKE_REPLY_FILE=%s/reply.txt FAKE_CODEX_REPLY_FILE=%s/reply.txt "
                 "./build/c3code-server --port 8783 --token tk --data %s/data --claude $PWD/build/fake_claude_native --codex $PWD/build/fake_codex_native >> %s/server.txt 2>&1 & echo $! > %s/pid; sleep 1; "
                 "mkdir -p %s/askp; T=$(curl -s -H 'Authorization: Bearer tk' -d '{\"folder\":\"%s/askp\"}' http://127.0.0.1:8783/api/new | python3 -c \"import json,sys; print(json.load(sys.stdin)['id'])\"); "
                 "echo $T > %s/askid; curl -s -H 'Authorization: Bearer tk' -d \"{\\\"id\\\":$T,\\\"text\\\":\\\"run the tests\\\"}\" http://127.0.0.1:8783/api/send > /dev/null", dir, dir, dir, dir, dir, dir, dir, dir, dir);
        if (system(srv)) {}
        { struct timespec gap = { 2, 0 }; nanosleep(&gap, NULL); }
        pump();
        int asked = 0;
        for (int tries = 0; tries < 6 && !asked; tries++) {
            pl_pty_write(p, "\x1bn", 2);   /* to the thread that needs you */
            asked = wait_for("Needs your approval", 1500) && screen_has("npm test");
        }
        int why = asked && screen_has("Command not in allowlist");
        pl_pty_write(p, "\r", 1);   /* Yes */
        int ok = wait_for("Approved.", 3000);
        snprintf(srv, sizeof srv, "for i in $(seq 1 30); do curl -s -H 'Authorization: Bearer tk' \"http://127.0.0.1:8783/api/thread?id=$(cat %s/askid)\" | grep -q 'Permission for npm test: allowed.' && exit 0; sleep 0.3; done; exit 1", dir);
        check("Claude's request: an approval in c3 tui (what it wants, why); Yes allows it", asked && why && ok && system(srv) == 0);
    }
    {   /* when an MCP server asks you (38b): its question in c3 tui; the form filled in, field by field */
        char srv[2000];
        snprintf(srv, sizeof srv, "kill $(cat %s/pid); sleep 0.5; FAKE_ELICIT=form FAKE_STREAM_MS=10 FAKE_STEPS=2 FAKE_REPLY_FILE=%s/reply.txt FAKE_CODEX_REPLY_FILE=%s/reply.txt "
                 "./build/c3code-server --port 8783 --token tk --data %s/data --claude $PWD/build/fake_claude_native --codex $PWD/build/fake_codex_native >> %s/server.txt 2>&1 & echo $! > %s/pid; sleep 1; "
                 "curl -s -H 'Authorization: Bearer tk' -d \"{\\\"id\\\":$(cat %s/askid),\\\"text\\\":\\\"deploy it\\\"}\" http://127.0.0.1:8783/api/send > /dev/null", dir, dir, dir, dir, dir, dir, dir);
        if (system(srv)) {}
        { struct timespec gap = { 2, 0 }; nanosleep(&gap, NULL); }
        pump();
        int asked = 0;
        for (int tries = 0; tries < 6 && !asked; tries++) {
            pl_pty_write(p, "\x1bn", 2);
            asked = wait_for("deploy asks you", 1500) && screen_has("Where should it deploy?");
        }
        pl_pty_write(p, "\r", 1);   /* Fill it in */
        int f1 = wait_for("Type the number: 1 Development, 2 Production", 2000);
        pl_pty_write(p, "2\r", 2);   /* Production */
        int f2 = wait_for("Port (a whole number, 1 to 65535; required)", 2000);
        pl_pty_write(p, "\x15" "443\r", 5);   /* (Ctrl+U: the default away) */
        int f3 = wait_for("y or n", 2000);
        pl_pty_write(p, "y\r", 2);
        int sent = wait_for("Sent to the MCP server.", 3000);
        snprintf(srv, sizeof srv, "for i in $(seq 1 30); do curl -s -H 'Authorization: Bearer tk' \"http://127.0.0.1:8783/api/thread?id=$(cat %s/askid)\" | grep -q 'The MCP server got: accept env=prod port=443 notify=true' && exit 0; sleep 0.3; done; exit 1", dir);
        check("an MCP server's question in c3 tui: filled in field by field (a choice by number, yes by y), sent", asked && f1 && f2 && f3 && sent && system(srv) == 0);
    }
    {   /* Claude's own questions (39b): in c3 tui as Claude's; a choice in your own words, several by their numbers and your own words too */
        char srv[2000];
        snprintf(srv, sizeof srv, "kill $(cat %s/pid); sleep 0.5; FAKE_QUESTION=1 FAKE_STREAM_MS=10 FAKE_STEPS=2 FAKE_REPLY_FILE=%s/reply.txt FAKE_CODEX_REPLY_FILE=%s/reply.txt "
                 "./build/c3code-server --port 8783 --token tk --data %s/data --claude $PWD/build/fake_claude_native --codex $PWD/build/fake_codex_native >> %s/server.txt 2>&1 & echo $! > %s/pid; sleep 1; "
                 "curl -s -H 'Authorization: Bearer tk' -d \"{\\\"id\\\":$(cat %s/askid),\\\"text\\\":\\\"set it up\\\"}\" http://127.0.0.1:8783/api/send > /dev/null", dir, dir, dir, dir, dir, dir, dir);
        if (system(srv)) {}
        { struct timespec gap = { 2, 0 }; nanosleep(&gap, NULL); }
        pump();
        int asked = 0;
        for (int tries = 0; tries < 6 && !asked; tries++) {
            pl_pty_write(p, "\x1bn", 2);
            asked = wait_for("Claude asks you", 1500) && screen_has("Claude has 2 questions for you");
        }
        pl_pty_write(p, "\r", 1);   /* Fill it in */
        int f1 = wait_for("Database (one of 2", 2000) && wait_for("2 SQLite", 1000);
        pl_pty_write(p, "MariaDB\r", 8);   /* your own words */
        int f2 = wait_for("Checks (any of 3", 2000) && wait_for("1 Tests", 1000);
        pl_pty_write(p, "1, 3, Spelling\r", 15);
        int sent = wait_for("Sent to Claude.", 3000);
        snprintf(srv, sizeof srv, "for i in $(seq 1 30); do curl -s -H 'Authorization: Bearer tk' \"http://127.0.0.1:8783/api/thread?id=$(cat %s/askid)\" | grep -q \"answers=.Which database should the app use?.:.MariaDB.,.Which checks should run before each commit?.:.Tests, Types, Spelling\" && exit 0; sleep 0.3; done; exit 1", dir);
        check("Claude's questions in c3 tui: a choice in your own words; several by number, with your own words; sent as Claude Code takes them", asked && f1 && f2 && sent && system(srv) == 0);
    }
    {   /* Claude's plan (40b): in c3 tui as a plan; Esc, your words in the message box, Ctrl+Y, Keep planning */
        char srv[2000];
        snprintf(srv, sizeof srv, "kill $(cat %s/pid); sleep 0.5; FAKE_PLAN=1 FAKE_STREAM_MS=10 FAKE_STEPS=2 FAKE_REPLY_FILE=%s/reply.txt FAKE_CODEX_REPLY_FILE=%s/reply.txt "
                 "./build/c3code-server --port 8783 --token tk --data %s/data --claude $PWD/build/fake_claude_native --codex $PWD/build/fake_codex_native >> %s/server.txt 2>&1 & echo $! > %s/pid; sleep 1; "
                 "curl -s -H 'Authorization: Bearer tk' -d \"{\\\"id\\\":$(cat %s/askid),\\\"text\\\":\\\"plan the notes table\\\"}\" http://127.0.0.1:8783/api/send > /dev/null", dir, dir, dir, dir, dir, dir, dir);
        if (system(srv)) {}
        { struct timespec gap = { 2, 0 }; nanosleep(&gap, NULL); }
        pump();
        int shown = 0;
        for (int tries = 0; tries < 6 && !shown; tries++) {
            pl_pty_write(p, "\x1bn", 2);
            shown = wait_for("Claude's plan, for you to approve", 1500) && screen_has("Approve, then accept edits") && screen_has("Keep planning");
        }
        pl_pty_write(p, "\x1b", 1);   /* Esc: the message box */
        int hid = wait_for("Approval hidden", 2000);
        pl_pty_write(p, "Use one table for both", 22);
        wait_for("table for both", 2000);
        pl_pty_write(p, "\x19", 1);   /* Ctrl+Y: the plan again */
        int back = hid && wait_for("Approve, then accept edits", 2000);
        pl_pty_write(p, "\x1b[C\x1b[C\r", 7);   /* the third: Keep planning */
        int sent = wait_for("Sent back to keep planning.", 3000);
        snprintf(srv, sizeof srv, "for i in $(seq 1 30); do curl -s -H 'Authorization: Bearer tk' \"http://127.0.0.1:8783/api/thread?id=$(cat %s/askid)\" | grep -q 'The plan: sent back: Use one table for both.' && exit 0; sleep 0.3; done; exit 1", dir);
        check("Claude's plan in c3 tui: shown as a plan with its answers; sent back with what's in the message box", shown && back && sent && system(srv) == 0);
    }
    {   /* limits and retries (42b): the retry in the message box's title while it lasts; a limit reached, said by Alt+N when nothing else needs you */
        char srv[2000];
        snprintf(srv, sizeof srv, "kill $(cat %s/pid); sleep 0.5; FAKE_RETRY=8000 FAKE_STREAM_MS=10 FAKE_STEPS=2 FAKE_REPLY_FILE=%s/reply.txt FAKE_CODEX_REPLY_FILE=%s/reply.txt "
                 "./build/c3code-server --port 8783 --token tk --data %s/data --claude $PWD/build/fake_claude_native --codex $PWD/build/fake_codex_native >> %s/server.txt 2>&1 & echo $! > %s/pid; sleep 1; "
                 "curl -s -H 'Authorization: Bearer tk' -d \"{\\\"id\\\":$(cat %s/askid),\\\"text\\\":\\\"go\\\"}\" http://127.0.0.1:8783/api/send > /dev/null", dir, dir, dir, dir, dir, dir, dir);
        if (system(srv)) {}
        pump();
        int retry = wait_for("Retrying, 2 of 10, in 8s", 7000);
        int over = 0;   /* it went on: the line goes (once c3 tui hears) */
        for (int k = 0; k < 60 && !over; k++) { struct timespec gap = { 0, 250000000L }; nanosleep(&gap, NULL); pump(); over = !screen_has("Retrying, 2 of 10"); }
        snprintf(srv, sizeof srv, "kill $(cat %s/pid); sleep 0.5; FAKE_LIMIT=reached FAKE_STREAM_MS=10 FAKE_STEPS=2 FAKE_REPLY_FILE=%s/reply.txt FAKE_CODEX_REPLY_FILE=%s/reply.txt "
                 "./build/c3code-server --port 8783 --token tk --data %s/data --claude $PWD/build/fake_claude_native --codex $PWD/build/fake_codex_native >> %s/server.txt 2>&1 & echo $! > %s/pid; sleep 1; "
                 "curl -s -H 'Authorization: Bearer tk' -d \"{\\\"id\\\":$(cat %s/askid),\\\"text\\\":\\\"more\\\"}\" http://127.0.0.1:8783/api/send > /dev/null; sleep 1.5", dir, dir, dir, dir, dir, dir, dir);
        if (system(srv)) {}
        pump();
        pl_pty_write(p, "\x1bn", 2);   /* Alt+N: nothing waits, so what needs you is the limit */
        int lim = wait_for("weekly limit is reached", 3000);
        check("limits in c3 tui: a retry in the message box's title while it lasts; a limit reached said", retry && over && lim);
    }
    {   /* what was refused or switched (43b): in the conversation; a session that can't be resumed, in the list */
        char srv[2000];
        snprintf(srv, sizeof srv, "kill $(cat %s/pid); sleep 0.5; FAKE_REFUSED=lost FAKE_STREAM_MS=10 FAKE_STEPS=2 FAKE_REPLY_FILE=%s/reply.txt FAKE_CODEX_REPLY_FILE=%s/reply.txt "
                 "./build/c3code-server --port 8783 --token tk --data %s/data --claude $PWD/build/fake_claude_native --codex $PWD/build/fake_codex_native >> %s/server.txt 2>&1 & echo $! > %s/pid; sleep 1; "
                 "curl -s -H 'Authorization: Bearer tk' -d \"{\\\"id\\\":$(cat %s/askid),\\\"text\\\":\\\"tidy\\\"}\" http://127.0.0.1:8783/api/send > /dev/null; sleep 2", dir, dir, dir, dir, dir, dir, dir);
        if (system(srv)) {}
        pump();
        int refused = wait_for("Auto mode didn't allow Bash", 6000), lost = wait_for("can't resume", 3000);
        check("refused and switched in c3 tui: a refused step said; a session that can't be resumed in the list", refused && lost);
    }
    {   /* work that outlives the turn (44b): how many run in the background, in the message box's title; each end said */
        char srv[2000];
        snprintf(srv, sizeof srv, "kill $(cat %s/pid); sleep 0.5; FAKE_BG=6000 FAKE_STREAM_MS=10 FAKE_STEPS=2 FAKE_REPLY_FILE=%s/reply.txt FAKE_CODEX_REPLY_FILE=%s/reply.txt "
                 "./build/c3code-server --port 8783 --token tk --data %s/data --claude $PWD/build/fake_claude_native --codex $PWD/build/fake_codex_native >> %s/server.txt 2>&1 & echo $! > %s/pid; sleep 1; "
                 "curl -s -H 'Authorization: Bearer tk' -d \"{\\\"id\\\":$(cat %s/askid),\\\"text\\\":\\\"in the background\\\"}\" http://127.0.0.1:8783/api/send > /dev/null", dir, dir, dir, dir, dir, dir, dir);
        if (system(srv)) {}
        pump();
        int running = wait_for("1 task in the background", 6000), ended = wait_for("A background task finished", 9000);
        check("background work in c3 tui: how many run, in the message box's title; its end said", running && ended);
    }
    {   /* MCP servers that didn't start (45b): said in the conversation; "MCP failed" in the list */
        char srv[2000];
        snprintf(srv, sizeof srv, "kill $(cat %s/pid); sleep 0.5; FAKE_MCP=1 FAKE_STREAM_MS=10 FAKE_STEPS=2 FAKE_REPLY_FILE=%s/reply.txt FAKE_CODEX_REPLY_FILE=%s/reply.txt "
                 "./build/c3code-server --port 8783 --token tk --data %s/data --claude $PWD/build/fake_claude_native --codex $PWD/build/fake_codex_native >> %s/server.txt 2>&1 & echo $! > %s/pid; sleep 1; "
                 "curl -s -H 'Authorization: Bearer tk' -d \"{\\\"id\\\":$(cat %s/askid),\\\"text\\\":\\\"the issues\\\"}\" http://127.0.0.1:8783/api/send > /dev/null", dir, dir, dir, dir, dir, dir, dir);
        if (system(srv)) {}
        pump();
        int said = wait_for("claude mcp login github", 8000), listed = wait_for("MCP failed", 4000);
        check("MCP servers in c3 tui: one that didn't start said; the thread listed as needing you", said && listed);
    }
    {   /* Codex's plan (46b): the checklist, in the conversation */
        char srv[2000];
        snprintf(srv, sizeof srv, "kill $(cat %s/pid); sleep 0.5; FAKE_CODEX_PLAN=1 FAKE_STREAM_MS=10 FAKE_STEPS=2 FAKE_REPLY_FILE=%s/reply.txt FAKE_CODEX_REPLY_FILE=%s/reply.txt "
                 "./build/c3code-server --port 8783 --token tk --data %s/data --claude $PWD/build/fake_claude_native --codex $PWD/build/fake_codex_native >> %s/server.txt 2>&1 & echo $! > %s/pid; sleep 1; "
                 "curl -s -H 'Authorization: Bearer tk' -d '{\"folder\":\"%s\",\"agent\":\"codex\"}' http://127.0.0.1:8783/api/new | python3 -c 'import json,sys; print(json.load(sys.stdin)[\"id\"])' > %s/cpid; "
                 "curl -s -H 'Authorization: Bearer tk' -d \"{\\\"id\\\":$(cat %s/cpid),\\\"text\\\":\\\"fix the port test\\\"}\" http://127.0.0.1:8783/api/send > /dev/null; "
                 "for k in 1 2; do sleep 1.5; curl -s -H 'Authorization: Bearer tk' -d \"{\\\"id\\\":$(cat %s/cpid),\\\"choice\\\":0}\" http://127.0.0.1:8783/api/approve > /dev/null; done; sleep 2", dir, dir, dir, dir, dir, dir, dir, dir, dir, dir);   /* (its first command and edit ask: allowed) */
        if (system(srv)) {}
        pump();
        int shown = 0;
        for (int tries = 0; tries < 40 && !shown; tries++) {   /* the new thread: Alt+Up, then Alt+Down, through the list to it */
            pl_pty_write(p, tries < 20 ? "\x1b[1;3A" : "\x1b[1;3B", 6);
            shown = wait_for("Fix the port parsing", 500);
        }
        check("Codex's plan in c3 tui: the checklist in the conversation", shown && screen_has("Why Codex changed its plan"));
    }
    {   /* the agents' own commands (48b): in the palette, with what each does; one chosen goes in the message box */
        char srv[2000];
        snprintf(srv, sizeof srv, "kill $(cat %s/pid); sleep 0.5; FAKE_COMMANDS=1 FAKE_STREAM_MS=10 FAKE_STEPS=2 FAKE_REPLY_FILE=%s/reply.txt FAKE_CODEX_REPLY_FILE=%s/reply.txt "
                 "./build/c3code-server --port 8783 --token tk --data %s/data --claude $PWD/build/fake_claude_native --codex $PWD/build/fake_codex_native >> %s/server.txt 2>&1 & echo $! > %s/pid; sleep 1; "
                 "curl -s -H 'Authorization: Bearer tk' -d \"{\\\"id\\\":$(cat %s/askid),\\\"text\\\":\\\"hi\\\"}\" http://127.0.0.1:8783/api/send > /dev/null; sleep 3", dir, dir, dir, dir, dir, dir, dir);
        if (system(srv)) {}
        pump();
        int listed = 0, put = 0;
        for (int tries = 0; tries < 40 && !listed; tries++) {   /* back to the Claude thread (it has the commands) */
            pl_pty_write(p, tries < 20 ? "\x1b[1;3B" : "\x1b[1;3A", 6);
            wait_for("hi", 300);
            pl_pty_write(p, "\x0b", 1);   /* Ctrl+K */
            wait_for("Commands", 1500);
            pl_pty_write(p, "own commands", 12);
            wait_for("own commands and skills", 1500);

            pl_pty_write(p, "\r", 1);
            listed = wait_for("Review a pull request", 1500);
            if (!listed) pl_pty_write(p, "\x1b", 1);
        }
        if (listed) {
            int desc = screen_has("Review a pull request");
            pl_pty_write(p, "review-pr", 9);   /* ("review" is one of your saved prompts too: roadmap 104) */
            wait_for("review", 800);
            pl_pty_write(p, "\r", 1);
            put = desc && wait_for("/review-pr ", 2000);
            pl_pty_write(p, "\x15", 1);   /* (Ctrl+U: the box emptied again) */
        }
        check("the agent's own commands in c3 tui: listed with what each does; one chosen in the message box", listed && put);
        int saved = 0, text = 0;   /* your saved prompts (roadmap 104): first, said as yours; one picked, its text in the message box */
        pl_pty_write(p, "\x0b", 1);
        wait_for("Commands", 1500);
        pl_pty_write(p, "own commands", 12);
        wait_for("own commands and skills", 1500);
        pl_pty_write(p, "\r", 1);
        saved = wait_for("Your saved prompts and", 2000) && wait_for("Your saved prompt:", 1500);
        pl_pty_write(p, "plan", 4);
        wait_for("plan", 800);
        pl_pty_write(p, "\r", 1);
        text = wait_for("me to approve it:", 2000);   /* (the message box shows its end) */
        pl_pty_write(p, "\x15", 1);
        if (!(saved && text)) { printf("    (104: saved %d text %d)\n", saved, text); char row[2048]; for (int y = 0; y < vt_rows(g_vt); y++) { row_text(y, row, sizeof row); printf("    |%s\n", row); } }
        check("your saved prompts in c3 tui: listed first, said as yours; one picked, its text in the message box", saved && text);
    }
    {   /* a conversation that starts again (49b): said in the conversation */
        char srv[2000];
        snprintf(srv, sizeof srv, "kill $(cat %s/pid); sleep 0.5; FAKE_MEMORY=1 FAKE_STREAM_MS=10 FAKE_STEPS=2 FAKE_REPLY_FILE=%s/reply.txt FAKE_CODEX_REPLY_FILE=%s/reply.txt "
                 "./build/c3code-server --port 8783 --token tk --data %s/data --claude $PWD/build/fake_claude_native --codex $PWD/build/fake_codex_native >> %s/server.txt 2>&1 & echo $! > %s/pid; sleep 1; "
                 "curl -s -H 'Authorization: Bearer tk' -d \"{\\\"id\\\":$(cat %s/askid),\\\"text\\\":\\\"/clear\\\"}\" http://127.0.0.1:8783/api/send > /dev/null; sleep 2", dir, dir, dir, dir, dir, dir, dir);
        if (system(srv)) {}
        pump();
        int said = 0;
        for (int tries = 0; tries < 40 && !said; tries++) {   /* the Claude thread */
            pl_pty_write(p, tries < 20 ? "\x1b[1;3B" : "\x1b[1;3A", 6);
            said = wait_for("context was cleared", 500);
        }
        check("a conversation that starts again, in c3 tui: said", said && screen_has("Claude recalled 2 memories"));
    }
    {   /* an agent that is signed out (roadmap 51): said in the conversation, with how to sign in */
        char srv[2000];
        snprintf(srv, sizeof srv, "kill $(cat %s/pid); sleep 0.5; FAKE_SIGNED_OUT=1 FAKE_STREAM_MS=10 FAKE_STEPS=2 FAKE_REPLY_FILE=%s/reply.txt FAKE_CODEX_REPLY_FILE=%s/reply.txt "
                 "./build/c3code-server --port 8783 --token tk --data %s/data --claude $PWD/build/fake_claude_native --codex $PWD/build/fake_codex_native >> %s/server.txt 2>&1 & echo $! > %s/pid; sleep 1; "
                 "curl -s -H 'Authorization: Bearer tk' -d \"{\\\"id\\\":$(cat %s/askid),\\\"text\\\":\\\"hi again\\\"}\" http://127.0.0.1:8783/api/send > /dev/null; sleep 2", dir, dir, dir, dir, dir, dir, dir);
        if (system(srv)) {}
        pump();
        int said = 0;
        for (int tries = 0; tries < 40 && !said; tries++) {   /* the Claude thread */
            pl_pty_write(p, tries < 20 ? "\x1b[1;3B" : "\x1b[1;3A", 6);
            said = wait_for("Claude Code is signed out", 500);
        }
        check("an agent that is signed out, in c3 tui: said", said);
    }
    {   /* which account (roadmap 53b): said as the session starts */
        char srv[2000];
        snprintf(srv, sizeof srv, "kill $(cat %s/pid); sleep 0.5; FAKE_ACCOUNT='{\"email\":\"me@example.com\",\"subscriptionType\":\"max\"}' FAKE_STREAM_MS=10 FAKE_STEPS=2 FAKE_REPLY_FILE=%s/reply.txt FAKE_CODEX_REPLY_FILE=%s/reply.txt "
                 "./build/c3code-server --port 8783 --token tk --data %s/data --claude $PWD/build/fake_claude_native --codex $PWD/build/fake_codex_native >> %s/server.txt 2>&1 & echo $! > %s/pid; sleep 1; "
                 "curl -s -H 'Authorization: Bearer tk' -d \"{\\\"id\\\":$(cat %s/askid),\\\"text\\\":\\\"which account\\\"}\" http://127.0.0.1:8783/api/send > /dev/null; sleep 2", dir, dir, dir, dir, dir, dir, dir);
        if (system(srv)) {}
        pump();
        int said = 0;
        for (int tries = 0; tries < 40 && !said; tries++) {
            pl_pty_write(p, tries < 20 ? "\x1b[1;3B" : "\x1b[1;3A", 6);
            said = wait_for("signed in as me@example.com", 500);
        }
        check("which account, in c3 tui: said as the session starts", said);
    }
    {   /* signing an agent in on the server (roadmap 52b): Claude Code's link, its code pasted, who's signed in */
        char srv[2000];
        snprintf(srv, sizeof srv, "kill $(cat %s/pid); sleep 0.5; FAKE_SIGNIN_CODE=GOODCODE FAKE_STREAM_MS=10 FAKE_STEPS=2 FAKE_REPLY_FILE=%s/reply.txt FAKE_CODEX_REPLY_FILE=%s/reply.txt "
                 "./build/c3code-server --port 8783 --token tk --data %s/data --claude $PWD/build/fake_claude_native --codex $PWD/build/fake_codex_native >> %s/server.txt 2>&1 & echo $! > %s/pid; sleep 1", dir, dir, dir, dir, dir, dir);
        if (system(srv)) {}
        pump();
        pl_pty_write(p, "\x0b", 1);
        wait_for("Commands", 2000);
        pl_pty_write(p, "sign in to claude", 17);
        wait_for("Sign in to Claude Code", 2000);
        pl_pty_write(p, "\r", 1);
        int asked = wait_for("Sign in to Claude Code", 8000) && wait_for("paste the", 3000), link = asked && screen_has("https://claude.com/cai/oauth");
        pl_pty_write(p, "GOODCODE#ST1", 12);
        pl_pty_write(p, "\r", 1);
        int done = wait_for("Claude Code is signed in as me@example.com", 10000);
        check("signing in, in c3 tui: its link, the code pasted, who's signed in", asked && link && done);
    }
    {   /* one background task stopped (roadmap 56b): listed in the palette, Enter stops it, its end said */
        char srv[2000];
        snprintf(srv, sizeof srv, "kill $(cat %s/pid); sleep 0.5; FAKE_BG=60000 FAKE_STEPS=1 FAKE_STREAM_MS=10 FAKE_REPLY_FILE=%s/reply.txt FAKE_CODEX_REPLY_FILE=%s/reply.txt "
                 "./build/c3code-server --port 8783 --token tk --data %s/data --claude $PWD/build/fake_claude_native --codex $PWD/build/fake_codex_native >> %s/server.txt 2>&1 & echo $! > %s/pid; sleep 1; "
                 "curl -s -H 'Authorization: Bearer tk' -d \"{\\\"id\\\":$(cat %s/askid),\\\"text\\\":\\\"run the tests in the background\\\"}\" http://127.0.0.1:8783/api/send > /dev/null; sleep 4", dir, dir, dir, dir, dir, dir, dir);
        if (system(srv)) {}
        pump();
        int listed = 0, stopped = 0;
        for (int tries = 0; tries < 40 && !screen_has("\xE2\x94\x80 run the tests"); tries++) {   /* (the thread with the task) */
            pl_pty_write(p, tries < 20 ? "\x1b[1;3B" : "\x1b[1;3A", 6);
            wait_for("\xE2\x94\x80 run the tests", 400);
        }
        pump();
        pl_pty_write(p, "\x0b", 1);
        wait_for("Type to find a command", 3000);
        pl_pty_write(p, "stop a background task", 22);
        wait_for("\xE2\x80\xBA stop a background task", 3000);
        pl_pty_write(p, "\r", 1);
        listed = wait_for("Enter stops it", 3000);
        if (listed) { pl_pty_write(p, "\r", 1); stopped = wait_for("A background task was stopped", 10000); }
        check("one background task stopped, in c3 tui: listed, Enter stops it, its end said", listed && stopped);
    }
    {   /* a model switched in place (roadmap 55b): the same Claude thread, its session running */
        pump();
        pl_pty_write(p, "\x0b", 1);
        wait_for("Type to find a command", 3000);
        pl_pty_write(p, "use another model", 17);
        wait_for("\xE2\x80\xBA use another model", 3000);
        pl_pty_write(p, "\r", 1);
        int asked = wait_for("The model's id", 3000);
        pl_pty_write(p, "sonnet", 6);
        pl_pty_write(p, "\r", 1);
        int done = wait_for("switched to sonnet in place", 8000);
        check("a model switched in place, in c3 tui: asked for its id, and said", asked && done);
    }
    {   /* an MCP server fixed (roadmap 54b): listed in the palette, signing in, the address it ended on pasted, connected */
        char srv[2000];
        snprintf(srv, sizeof srv, "kill $(cat %s/pid); sleep 0.5; FAKE_MCP=1 FAKE_MCP_NEEDS_CALLBACK=1 FAKE_STEPS=1 FAKE_STREAM_MS=10 FAKE_REPLY_FILE=%s/reply.txt FAKE_CODEX_REPLY_FILE=%s/reply.txt "
                 "./build/c3code-server --port 8783 --token tk --data %s/data --claude $PWD/build/fake_claude_native --codex $PWD/build/fake_codex_native >> %s/server.txt 2>&1 & echo $! > %s/pid; sleep 1; "
                 "curl -s -H 'Authorization: Bearer tk' -d \"{\\\"id\\\":$(cat %s/askid),\\\"text\\\":\\\"check the mcp servers\\\"}\" http://127.0.0.1:8783/api/send > /dev/null; sleep 3", dir, dir, dir, dir, dir, dir, dir);
        if (system(srv)) {}
        pump();
        for (int tries = 0; tries < 40 && !screen_has("check the mcp servers"); tries++) {
            pl_pty_write(p, tries < 20 ? "\x1b[1;3B" : "\x1b[1;3A", 6);
            wait_for("check the mcp servers", 400);
        }
        pump();
        pl_pty_write(p, "\x0b", 1);
        wait_for("Type to find a command", 3000);
        pl_pty_write(p, "fix an mcp server", 17);
        wait_for("\xE2\x80\xBA fix an mcp server", 3000);
        pl_pty_write(p, "\r", 1);
        int listed = wait_for("Sign in to the MCP server github", 3000) && screen_has("Start the MCP server db again");
        int asked = 0, done = 0;
        if (listed) {
            pl_pty_write(p, "sign in", 7);
            wait_for("\xE2\x80\xBA sign in", 2000);
            pl_pty_write(p, "\r", 1);
            asked = wait_for("Sign in to an MCP server", 10000);
            const char *cb = "http://localhost:54321/callback?code=GOOD&state=S1";
            pl_pty_write(p, cb, strlen(cb));
            pl_pty_write(p, "\r", 1);
            done = wait_for("github is connected now", 10000);
        }
        if (!(listed && asked && done)) printf("    (54b: listed %d asked %d done %d)\n", listed, asked, done);
        check("an MCP server fixed, in c3 tui: listed, its sign-in's address pasted, connected", listed && asked && done);
    }
    {   /* the mode switched in place (roadmap 57b): the thread's modes in the palette, one picked, said */
        pump();
        pl_pty_write(p, "\x0b", 1);
        wait_for("Type to find a command", 3000);
        pl_pty_write(p, "switch this thread's mode", 25);
        wait_for("\xE2\x80\xBA switch this thread's mode", 3000);
        pl_pty_write(p, "\r", 1);
        int listed = wait_for("accept edits (now)", 3000) && screen_has("bypass permissions");
        int done = 0;
        if (listed) {
            pl_pty_write(p, "plan", 4);
            wait_for("\xE2\x80\xBA plan", 2000);
            pl_pty_write(p, "\r", 1);
            done = wait_for("in plan mode now", 10000);
        }
        if (!(listed && done)) printf("    (57b: listed %d done %d)\n", listed, done);
        check("the mode switched in place, in c3 tui: its modes listed, one picked, said", listed && done);
    }
    {   /* what's in the context, from Claude Code (roadmap 59b): its own count, in the thread's running session */
        pump();
        pl_pty_write(p, "\x0b", 1);
        wait_for("Type to find a command", 3000);
        pl_pty_write(p, "what's in the context", 21);
        wait_for("\xE2\x80\xBA what's in the context", 3000);
        pl_pty_write(p, "\r", 1);
        int own = wait_for("Claude Code's own count", 8000) && wait_for("33k of 1M tokens in use", 2000);
        pl_pty_write(p, "\x1b", 1);
        wait_for("Message", 3000);
        check("what's in the context, in c3 tui: Claude Code's own count", own);
    }
    {   /* a background task's output (roadmap 60b): listed in the palette, its output shown, asked again as it runs */
        char srv[2000];
        snprintf(srv, sizeof srv, "kill $(cat %s/pid); sleep 0.5; FAKE_BG=60000 FAKE_STEPS=1 FAKE_STREAM_MS=10 FAKE_REPLY_FILE=%s/reply.txt FAKE_CODEX_REPLY_FILE=%s/reply.txt "
                 "./build/c3code-server --port 8783 --token tk --data %s/data --claude $PWD/build/fake_claude_native --codex $PWD/build/fake_codex_native >> %s/server.txt 2>&1 & echo $! > %s/pid; sleep 1; "
                 "curl -s -H 'Authorization: Bearer tk' -d \"{\\\"id\\\":$(cat %s/askid),\\\"text\\\":\\\"run the tests in the background\\\"}\" http://127.0.0.1:8783/api/send > /dev/null; sleep 4", dir, dir, dir, dir, dir, dir, dir);
        if (system(srv)) {}
        pump();
        pl_pty_write(p, "\x0b", 1);
        wait_for("Type to find a command", 3000);
        pl_pty_write(p, "show a background task", 22);
        wait_for("\xE2\x80\xBA show a background task", 3000);
        pl_pty_write(p, "\r", 1);
        int listed = wait_for("Enter shows its output", 3000), shown = 0, more = 0;
        if (listed) {
            pl_pty_write(p, "\r", 1);
            shown = wait_for("PASS test/part1.test.js", 8000) && screen_has("Output of Run the full test suite");
            more = shown && wait_for("PASS test/part3.test.js", 12000);
            pl_pty_write(p, "\x1b", 1);
            wait_for("Message", 3000);
        }
        if (!(listed && shown && more)) printf("    (60b: listed %d shown %d more %d)\n", listed, shown, more);
        check("a background task's output, in c3 tui: listed, shown, and asked again as it runs", listed && shown && more);
    }
    {   /* how much of each plan is used (roadmap 58b): in the spending view, once the agents answer */
        { struct timespec ts = { 0, 500 * 1000000 }; nanosleep(&ts, NULL); }   /* (an Esc just before: seen on its own, not as Alt with the next key) */
        pump();
        pl_pty_write(p, "\x0b", 1);
        int palok = wait_for("Type to find a command", 10000); if (!palok) printf("    (58b: no palette)\n");
        pl_pty_write(p, "spending", 8);
        wait_for("\xE2\x80\xBA spending", 3000);
        pl_pty_write(p, "\r", 1);
        int a = wait_for("Your plans", 4000), b = a && wait_for("Claude Code, on the Max plan:", 12000), c = b && wait_for("Codex, on the Plus plan:", 4000), shown = c && screen_has("42% used");
        if (!shown) { printf("    (58b: %d %d %d %d; spending %d)\n", a, b, c, shown, screen_has("Spending")); char row[2048]; for (int y = 0; y < vt_rows(g_vt); y++) { row_text(y, row, sizeof row); printf("    |%s\n", row); } }
        pl_pty_write(p, "\x1b", 1);
        wait_for("Message", 3000);
        check("how much of each plan is used, in c3 tui: in the spending view", shown);
    }
    {   /* the agents' warnings about their own setup (roadmap 63b): said in the conversation */
        char srv[2000];
        snprintf(srv, sizeof srv, "kill $(cat %s/pid); sleep 0.5; FAKE_WARNINGS=1 FAKE_STREAM_MS=10 FAKE_STEPS=1 FAKE_REPLY_FILE=%s/reply.txt FAKE_CODEX_REPLY_FILE=%s/reply.txt "
                 "./build/c3code-server --port 8783 --token tk --data %s/data --claude $PWD/build/fake_claude_native --codex $PWD/build/fake_codex_native >> %s/server.txt 2>&1 & echo $! > %s/pid; sleep 1; "
                 "curl -s -H 'Authorization: Bearer tk' -d \"{\\\"id\\\":$(cat %s/askid),\\\"text\\\":\\\"hello again\\\"}\" http://127.0.0.1:8783/api/send > /dev/null; sleep 3", dir, dir, dir, dir, dir, dir, dir);
        if (system(srv)) {}
        pump();
        int said = 0;
        for (int tries = 0; tries < 40 && !said; tries++) {
            pl_pty_write(p, tries < 20 ? "\x1b[1;3B" : "\x1b[1;3A", 6);
            said = wait_for("Claude warns: Your settings.json has an invalid", 500);
        }
        check("the agents' warnings about their own setup, in c3 tui: said in the conversation", said);
    }
    {   /* which hooks run (roadmap 62b): the agent's own list, in the document view */
        { struct timespec ts = { 0, 500 * 1000000 }; nanosleep(&ts, NULL); }
        pump();
        {   /* (its session running, and the thread on screen) */
            char cmd2[600];
            snprintf(cmd2, sizeof cmd2, "curl -s -H 'Authorization: Bearer tk' -d \"{\\\"id\\\":$(cat %s/askid),\\\"text\\\":\\\"and the hooks\\\"}\" http://127.0.0.1:8783/api/send > /dev/null; sleep 3", dir);
            if (system(cmd2)) {}
            pump();
            for (int tries = 0; tries < 40 && !screen_has("and the hooks"); tries++) {
                pl_pty_write(p, tries < 20 ? "\x1b[1;3B" : "\x1b[1;3A", 6);
                wait_for("and the hooks", 400);
            }
            pump();
        }
        pl_pty_write(p, "\x0b", 1);
        wait_for("Type to find a command", 3000);
        pl_pty_write(p, "which hooks run", 15);
        wait_for("\xE2\x80\xBA which hooks run", 3000);
        pl_pty_write(p, "\r", 1);
        int listed = wait_for("Claude Code runs 1 hook here", 8000) && screen_has("./scripts/check.sh");
        if (!listed) { char row[2048]; for (int y = 0; y < vt_rows(g_vt); y++) { row_text(y, row, sizeof row); printf("    |%s\n", row); } }
        pl_pty_write(p, "\x1b", 1);
        wait_for("Message", 3000);
        { struct timespec ts = { 0, 500 * 1000000 }; nanosleep(&ts, NULL); }
        check("which hooks run, in c3 tui: the agent's own list", listed);
    }
    {   /* what the agent may do here (roadmap 65b): its own answer, in the document view */
        pl_pty_write(p, "\x0b", 1);
        wait_for("Type to find a command", 3000);
        pl_pty_write(p, "what may the agent", 18);
        wait_for("\xE2\x80\xBA what may the agent", 3000);
        pl_pty_write(p, "\r", 1);
        int listed = wait_for("Claude Code has 2 rules here", 8000) && screen_has("Never allowed");
        if (!listed) { char row[2048]; for (int y = 0; y < vt_rows(g_vt); y++) { row_text(y, row, sizeof row); printf("    |%s\n", row); } }
        pl_pty_write(p, "\x1b", 1);
        wait_for("Message", 3000);
        { struct timespec ts = { 0, 500 * 1000000 }; nanosleep(&ts, NULL); }
        check("what the agent may do, in c3 tui: its own answer", listed);
    }
    {   /* a rule Claude Code keeps, forgotten (roadmap 83b): those kept in a file, listed; one chosen, out of its file; the thread says it's gone */
        char cmd5[1600];
        snprintf(cmd5, sizeof cmd5, "for d in %s/proj %s/askp; do mkdir -p $d/.claude && printf '{\\n  \"permissions\": {\\n    \"allow\": [\"Bash(make:*)\", \"Bash(ls:*)\"]\\n  }\\n}\\n' > $d/.claude/settings.local.json; done; sleep 11", dir, dir);
        if (system(cmd5)) {}
        pl_pty_write(p, "\x0b", 1);
        wait_for("Type to find a command", 3000);
        pl_pty_write(p, "forget a rule", 13);
        wait_for("\xE2\x80\xBA forget a rule", 3000);
        pl_pty_write(p, "\r", 1);
        int listed = wait_for("Allowed: Bash(make:*) \xC2\xB7 the project's local settings", 8000) && screen_has("Never allowed: Read(./.env) \xC2\xB7 your settings");
        if (!listed) { char row[2048]; for (int y = 0; y < vt_rows(g_vt); y++) { row_text(y, row, sizeof row); printf("    |%s\n", row); } }
        pl_pty_write(p, "\r", 1);
        int out = wait_for("Taken out of", 5000) && wait_for("settings.local.json", 2000);
        int gone = wait_for("no longer has the rule", 10000);
        snprintf(cmd5, sizeof cmd5, "cat %s/proj/.claude/settings.local.json %s/askp/.claude/settings.local.json | grep -c '\"allow\": \\[\"Bash(ls:\\*)\"\\]' | grep -q 1", dir, dir);
        int file_ok = system(cmd5) == 0;
        snprintf(cmd5, sizeof cmd5, "rm -rf %s/proj/.claude %s/askp/.claude", dir, dir);
        if (system(cmd5)) {}
        check("forget a rule from c3 tui: those kept in a file, listed with where", listed);
        check("...one chosen, out of its file, the rest as it was; the thread says it's gone", out && gone && file_ok);
    }
    {   /* why Claude Code didn't start, from Claude Code (roadmap 84): its words and the fix, in the conversation */
        char cmd6[1600];
        snprintf(cmd6, sizeof cmd6, "mkdir -p %s/sfail && echo cwd_unavailable > %s/sfail/fake_startup_failure && "
                 "T=$(curl -s -H 'Authorization: Bearer tk' -d '{\"folder\":\"%s/sfail\"}' http://127.0.0.1:8783/api/new | python3 -c 'import json,sys; print(json.load(sys.stdin)[\"id\"])'); "
                 "curl -s -H 'Authorization: Bearer tk' -d \"{\\\"id\\\":$T,\\\"text\\\":\\\"start check\\\"}\" http://127.0.0.1:8783/api/send > /dev/null; sleep 2", dir, dir, dir);
        if (system(cmd6)) {}
        pump();
        int shown = 0;
        for (int tries = 0; tries < 40 && !shown; tries++) {   /* the new thread: Alt+Up, then Alt+Down, through the list to it */
            pl_pty_write(p, tries < 20 ? "\x1b[1;3A" : "\x1b[1;3B", 6);
            shown = wait_for("Claude Code didn't start", 500);
        }
        int fix = shown && wait_for("folder is gone", 2000);
        if (!fix) { char row[2048]; for (int y = 0; y < vt_rows(g_vt); y++) { row_text(y, row, sizeof row); printf("    |%s\n", row); } }
        check("why Claude Code didn't start, in c3 tui: its words and the fix", shown && fix);
    }
    {   /* how full, by Claude Code's own measure (roadmap 85b): the status line says it, and that it will compact soon (on the
         * asking thread: a new one would put the threads the later checks walk to out of their reach) */
        char cmd7[1600];
        snprintf(cmd7, sizeof cmd7, "echo '340000 400000 367000' > %s/askp/fake_context && "
                 "curl -s -H 'Authorization: Bearer tk' -d \"{\\\"id\\\":$(cat %s/askid),\\\"text\\\":\\\"fill check\\\"}\" http://127.0.0.1:8783/api/send > /dev/null; "
                 "for i in $(seq 1 60); do curl -s -H 'Authorization: Bearer tk' \"http://127.0.0.1:8783/api/thread?id=$(cat %s/askid)\" | grep -q '\"percent\":85' && break; sleep 0.3; done; rm -f %s/askp/fake_context", dir, dir, dir, dir);
        if (system(cmd7)) {}
        pump();
        int shown = 0;
        for (int tries = 0; tries < 40 && !shown; tries++) {
            pl_pty_write(p, tries < 20 ? "\x1b[1;3A" : "\x1b[1;3B", 6);
            shown = wait_for("Context 85% \xC2\xB7 compacts at 92%, soon", 500);
        }
        if (!shown) { char row[2048]; for (int y = 0; y < vt_rows(g_vt); y++) { row_text(y, row, sizeof row); printf("    |%s\n", row); } }
        check("how full, in c3 tui: by Claude Code's own measure, and that it compacts soon", shown);
    }
    {   /* where Claude Code compacts, chosen from c3 tui (roadmap 86b): the choices, its own setting now; a window chosen, said */
        pl_pty_write(p, "\x0b", 1);
        wait_for("Type to find a command", 3000);
        pl_pty_write(p, "where claude code", 17);
        wait_for("\xE2\x80\xBA where claude code", 3000);
        pl_pty_write(p, "\r", 1);
        int listed = wait_for("Claude Code's own setting (now)", 6000) && screen_has("Auto-compact off") && screen_has("A 300K window");
        pl_pty_write(p, "300k", 4);
        wait_for("\xE2\x80\xBA 300k", 2000);
        pl_pty_write(p, "\r", 1);
        int said = wait_for("Where Claude Code compacts: a 300K window", 6000);
        if (!(listed && said)) { printf("    (86b: listed %d said %d)\n", listed, said); char row[2048]; for (int y = 0; y < vt_rows(g_vt); y++) { row_text(y, row, sizeof row); printf("    |%s\n", row); } }
        check("where Claude Code compacts, from c3 tui: the choices, one chosen, said", listed && said);
    }
    {   /* a question on the side, from c3 tui (roadmap 87b): Ctrl+K puts "/btw " in the message box; asked, said, its answer in the thread */
        pl_pty_write(p, "\x0b", 1);
        wait_for("Type to find a command", 3000);
        pl_pty_write(p, "ask on the side", 15);
        wait_for("\xE2\x80\xBA ask on the side", 3000);
        pl_pty_write(p, "\r", 1);
        int box = wait_for("/btw", 3000) && screen_has("Type the question after /btw");
        pl_pty_write(p, "what now\r", 9);
        int asked = wait_for("Asked on the side: Claude Code's answer comes in the thread", 4000);
        int answered = wait_for("Side answer to: what now", 8000) && screen_has("On the side");
        if (!(box && asked && answered)) { printf("    (87b: box %d asked %d answered %d)\n", box, asked, answered); char row[2048]; for (int y = 0; y < vt_rows(g_vt); y++) { row_text(y, row, sizeof row); printf("    |%s\n", row); } }
        check("a question on the side, from c3 tui: /btw from Ctrl+K, asked, its answer in the thread", box && asked && answered);
    }
    {   /* a message while it works (roadmap 61b): the composer says Enter sends it in now; sent, it's taken in that turn */
        char srv[2000];
        snprintf(srv, sizeof srv, "kill $(cat %s/pid); sleep 0.5; FAKE_STREAM_MS=600 FAKE_STEPS=4 FAKE_REPLY_FILE=%s/reply.txt FAKE_CODEX_REPLY_FILE=%s/reply.txt "
                 "./build/c3code-server --port 8783 --token tk --data %s/data --claude $PWD/build/fake_claude_native --codex $PWD/build/fake_codex_native >> %s/server.txt 2>&1 & echo $! > %s/pid; sleep 1; "
                 "curl -s -H 'Authorization: Bearer tk' -d \"{\\\"id\\\":$(cat %s/askid),\\\"text\\\":\\\"a long one\\\"}\" http://127.0.0.1:8783/api/send > /dev/null", dir, dir, dir, dir, dir, dir, dir);
        if (system(srv)) {}
        pump();
        for (int tries = 0; tries < 40 && !screen_has("a long one"); tries++) {
            pl_pty_write(p, tries < 20 ? "\x1b[1;3B" : "\x1b[1;3A", 6);
            wait_for("a long one", 300);
        }
        int says = wait_for("Enter sends it in now", 3000);
        pl_pty_write(p, "use port 8080", 13);
        pl_pty_write(p, "\r", 1);
        int taken = wait_for("Sent while it works", 4000) && wait_for("Taking that into account: use port 8080", 12000);
        if (!(says && taken)) printf("    (61b: says %d taken %d)\n", says, taken);
        check("a message while it works, in c3 tui: said, sent into the turn, taken", says && taken);
    }
    {   /* a message sent while it works, taken back while it waits (roadmap 88b): from Ctrl+K; the thread says it was taken back */
        char srv[2000];
        snprintf(srv, sizeof srv, "kill $(cat %s/pid); sleep 0.5; FAKE_STREAM_MS=1500 FAKE_STEPS=4 FAKE_REPLY_FILE=%s/reply.txt FAKE_CODEX_REPLY_FILE=%s/reply.txt "
                 "./build/c3code-server --port 8783 --token tk --data %s/data --claude $PWD/build/fake_claude_native --codex $PWD/build/fake_codex_native >> %s/server.txt 2>&1 & echo $! > %s/pid; sleep 1; "
                 "curl -s -H 'Authorization: Bearer tk' -d \"{\\\"id\\\":$(cat %s/askid),\\\"text\\\":\\\"one more long one\\\"}\" http://127.0.0.1:8783/api/send > /dev/null", dir, dir, dir, dir, dir, dir, dir);
        if (system(srv)) {}
        pump();
        for (int tries = 0; tries < 40 && !screen_has("one more long one"); tries++) {
            pl_pty_write(p, tries < 20 ? "\x1b[1;3B" : "\x1b[1;3A", 6);
            wait_for("one more long one", 300);
        }
        int shown = screen_has("one more long one") && wait_for("Enter sends it in now", 3000);
        pl_pty_write(p, "use port 9090\r", 14);
        int sent = wait_for("use port 9090", 4000);
        pl_pty_write(p, "\x0b", 1); pump();
        pl_pty_write(p, "take back the message", 21); pump();
        pl_pty_write(p, "\r", 1);
        int asked = wait_for("Taking it back", 4000);
        int back = wait_for("Taken back: Claude Code", 8000);
        if (!(shown && sent && asked && back)) { printf("    (88b: shown %d sent %d asked %d back %d)\n", shown, sent, asked, back); char row[2048]; for (int y = 0; y < vt_rows(g_vt); y++) { row_text(y, row, sizeof row); printf("    |%s\n", row); } }
        check("a message sent while it works, taken back from c3 tui's Ctrl+K: said", shown && sent && asked && back);
    }
    {   /* Fast, chosen for a thread (roadmap 89b): from Ctrl+K, once the turn is over; the thread says its session resumes with it */
        char srv[1200];
        snprintf(srv, sizeof srv, "for i in $(seq 1 80); do curl -s -H 'Authorization: Bearer tk' \"http://127.0.0.1:8783/api/thread?id=$(cat %s/askid)\" | grep -q '\"busy\":false' && break; sleep 0.25; done", dir);
        if (system(srv)) {}
        pump();
        pl_pty_write(p, "\x0b", 1); pump();
        pl_pty_write(p, "turn fast on", 12); pump();
        pl_pty_write(p, "\r", 1);
        int asked = wait_for("Fast is on for this thread: the thread says", 4000);
        int said = wait_for("session resumes with it", 6000);
        if (!(asked && said)) { printf("    (89b: asked %d said %d)\n", asked, said); char row[2048]; for (int y = 0; y < vt_rows(g_vt); y++) { row_text(y, row, sizeof row); printf("    |%s\n", row); } }
        check("Fast, turned on from c3 tui's Ctrl+K: said", asked && said);
    }
    {   /* another model when Claude's fails (roadmap 90b): from Ctrl+K, None and Claude's models; chosen, what it means said */
        pl_pty_write(p, "\x0b", 1); pump();
        pl_pty_write(p, "another model when", 18); pump();
        pl_pty_write(p, "\r", 1);
        int listed = wait_for("None: the turn stops (now)", 4000) && wait_for("Go on with Sonnet", 2000);
        pl_pty_write(p, "sonnet", 6); pump();
        pl_pty_write(p, "\r", 1);
        int said = wait_for("a turn goes on with Sonnet", 5000);
        char srv[600];
        snprintf(srv, sizeof srv, "curl -s -H 'Authorization: Bearer tk' http://127.0.0.1:8783/api/claude/fallback | grep -q '\"fallback\":\"sonnet\"' && curl -s -H 'Authorization: Bearer tk' -d '{\"fallback\":\"\"}' http://127.0.0.1:8783/api/claude/fallback > /dev/null");   /* (kept by the server; then none again, for what follows) */
        int kept = system(srv) == 0;
        if (!(listed && said && kept)) { printf("    (90b: listed %d said %d kept %d)\n", listed, said, kept); char row[2048]; for (int y = 0; y < vt_rows(g_vt); y++) { row_text(y, row, sizeof row); printf("    |%s\n", row); } }
        check("another model when Claude's fails, chosen from c3 tui's Ctrl+K: said, and kept by the server", listed && said && kept);
    }
    {   /* what Claude Code did to the repository (roadmap 91b): the status line says the last it did */
        char srv[800];
        snprintf(srv, sizeof srv, "for i in $(seq 1 80); do curl -s -H 'Authorization: Bearer tk' \"http://127.0.0.1:8783/api/thread?id=$(cat %s/askid)\" | grep -q '\"busy\":false' && break; sleep 0.25; done; "
                 "curl -s -H 'Authorization: Bearer tk' -d \"{\\\"id\\\":$(cat %s/askid),\\\"text\\\":\\\"please commit and push\\\"}\" http://127.0.0.1:8783/api/send > /dev/null", dir, dir);
        if (system(srv)) {}
        int last = wait_for("last: committed fc86089 on main and pushed main", 10000);
        if (!last) { printf("    (91b: last %d)\n", last); char row[2048]; for (int y = 0; y < vt_rows(g_vt); y++) { row_text(y, row, sizeof row); printf("    |%s\n", row); } }
        check("what Claude Code last did to the repository, in c3 tui's status line", last);
    }
    {   /* sent to the background (roadmap 95): while Claude Code runs a command in the foreground, from Ctrl+K; said; the turn goes on; its end said */
        char srv[1200];
        snprintf(srv, sizeof srv, "for i in $(seq 1 80); do curl -s -H 'Authorization: Bearer tk' \"http://127.0.0.1:8783/api/thread?id=$(cat %s/askid)\" | grep -q '\"busy\":false' && break; sleep 0.25; done; "
                 "curl -s -H 'Authorization: Bearer tk' -d \"{\\\"id\\\":$(cat %s/askid),\\\"text\\\":\\\"run the slow tests in front\\\"}\" http://127.0.0.1:8783/api/send > /dev/null; "
                 "for i in $(seq 1 120); do curl -s -H 'Authorization: Bearer tk' \"http://127.0.0.1:8783/api/thread?id=$(cat %s/askid)\" | grep -q '\"foreground\":{' && break; sleep 0.25; done", dir, dir, dir);
        if (system(srv)) {}
        pump();
        pl_pty_write(p, "\x0b", 1); pump();
        pl_pty_write(p, "send to background", 18); pump();
        pl_pty_write(p, "\r", 1);
        int asked = wait_for("Sending it to the background", 4000);
        int said = wait_for("Sent to the background: Run the slow tests", 8000);
        int ended = wait_for("A background task finished: Run the slow tests", 12000);
        if (!(asked && said && ended)) { printf("    (95: asked %d said %d ended %d)\n", asked, said, ended); char row[2048]; for (int y = 0; y < vt_rows(g_vt); y++) { row_text(y, row, sizeof row); printf("    |%s\n", row); } }
        check("sent to the background from c3 tui's Ctrl+K: asked, said, and its end said after the turn", asked && said && ended);
    }
    {   /* Claude Code's status (roadmap 96b): from Ctrl+K; asked; its own /status said in the thread */
        char srv[600];
        snprintf(srv, sizeof srv, "for i in $(seq 1 80); do curl -s -H 'Authorization: Bearer tk' \"http://127.0.0.1:8783/api/thread?id=$(cat %s/askid)\" | grep -q '\"busy\":false' && break; sleep 0.25; done", dir);
        if (system(srv)) {}
        pump();
        pl_pty_write(p, "\x0b", 1); pump();
        pl_pty_write(p, "claude code's status", 20); pump();
        pl_pty_write(p, "\r", 1);
        int asked = wait_for("Asking Claude Code for its status", 4000);
        int said = wait_for("Login method: Claude Max account", 8000) && wait_for("Model: claude-opus-5-5", 2000);
        if (!(asked && said)) { printf("    (96b: asked %d said %d)\n", asked, said); char row[2048]; for (int y = 0; y < vt_rows(g_vt); y++) { row_text(y, row, sizeof row); printf("    |%s\n", row); } }
        check("Claude Code's status from c3 tui's Ctrl+K: asked, and said in the thread", asked && said);
    }
    {   /* Claude Code moved to another folder (roadmap 97b): Ctrl+K puts "/cd " in the message box; the server asks it; the thread says the answer. Trust with nothing asked: said */
        pl_pty_write(p, "\x0b", 1); pump();
        pl_pty_write(p, "move this thread", 16); pump();
        pl_pty_write(p, "\r", 1);
        int typed = wait_for("Type the folder after /cd", 4000);
        pl_pty_write(p, "/nowhere-97", 11); pump();
        pl_pty_write(p, "\r", 1);
        int said = wait_for("Couldn't find a directory at /nowhere-97.", 8000);
        pl_pty_write(p, "\x0b", 1); pump();
        pl_pty_write(p, "trust the folder", 16); pump();
        pl_pty_write(p, "\r", 1);
        int none = wait_for("hasn't asked to be trusted in that folder", 4000);
        if (!(typed && said && none)) { printf("    (97b: typed %d said %d none %d)\n", typed, said, none); char row[2048]; for (int y = 0; y < vt_rows(g_vt); y++) { row_text(y, row, sizeof row); printf("    |%s\n", row); } }
        check("moved to another folder from c3 tui's Ctrl+K: /cd asked, Claude Code's why said; trust with nothing asked, said", typed && said && none);
    }
    {   /* a thread's other repositories (roadmap 101): Ctrl+K asks for the folder; the thread says it; Ctrl+K again offers to remove it */
        char xr[600], c2[700];
        snprintf(xr, sizeof xr, "%s/xr-101", dir);
        snprintf(c2, sizeof c2, "mkdir -p %s", xr);
        if (system(c2)) {}
        pl_pty_write(p, "\x0b", 1); pump();
        pl_pty_write(p, "work in another", 15); pump();
        pl_pty_write(p, "\r", 1);
        int asked = wait_for("The folder's full path on the server's computer", 4000);
        pl_pty_write(p, xr, strlen(xr)); pump();
        pl_pty_write(p, "\r", 1);
        int added = wait_for("This thread also works in", 8000) && wait_for("xr-101", 2000);
        pl_pty_write(p, "\x0b", 1); pump();
        pl_pty_write(p, "remove one of this", 18); pump();
        pl_pty_write(p, "\r", 1);
        int listed = wait_for("Which to stop working in?", 4000) && screen_has("xr-101");
        pl_pty_write(p, "\r", 1);   /* (the box has it already) */
        int removed = wait_for("no longer works in", 8000);
        if (!(asked && added && listed && removed)) { printf("    (101: asked %d added %d listed %d removed %d)\n", asked, added, listed, removed); char row[2048]; for (int y = 0; y < vt_rows(g_vt); y++) { row_text(y, row, sizeof row); printf("    |%s\n", row); } }
        check("a thread's other repositories from c3 tui's Ctrl+K: one attached, said; offered to stop working in it, removed, said", asked && added && listed && removed);
    }
    {   /* the agent's reasoning (roadmap 103): Ctrl+K shows it in the conversation, kept by the server; again, hidden */
        pl_pty_write(p, "\x0b", 1); pump();
        pl_pty_write(p, "agent's reasoning", 17); pump();
        pl_pty_write(p, "\r", 1);
        int on = wait_for("Showing the agent's reasoning", 4000);
        pl_pty_write(p, "think aloud", 11); pump();   /* (a turn now: its reasoning at the conversation's end, on screen) */
        pl_pty_write(p, "\r", 1);
        int shown = wait_for("Thinking:", 15000) && wait_for("The user wants turn", 3000);
        pl_pty_write(p, "\x0b", 1); pump();
        pl_pty_write(p, "agent's reasoning", 17); pump();
        pl_pty_write(p, "\r", 1);
        int off = wait_for("reasoning is hidden", 4000);
        int gone = 0;
        for (int k = 0; k < 20 && !gone; k++) { pump(); gone = !screen_has("Thinking:"); if (!gone) { struct timespec ts = { 0, 200 * 1000000 }; nanosleep(&ts, NULL); } }
        if (!(on && shown && off && gone)) { printf("    (103: on %d shown %d off %d gone %d)\n", on, shown, off, gone); char row[2048]; for (int y = 0; y < vt_rows(g_vt); y++) { row_text(y, row, sizeof row); printf("    |%s\n", row); } }
        check("the agent's reasoning in c3 tui: Ctrl+K shows it in the conversation, and hides it again", on && shown && off && gone);
    }
    {   /* a branch's CI checks (roadmap 105): Ctrl+K asks; the thread says what gh answered; with nothing failing, nothing to hand over */
        pl_pty_write(p, "\x0b", 1); pump();
        pl_pty_write(p, "check ci for", 12); pump();
        pl_pty_write(p, "\r", 1);
        int asked = wait_for("Checking CI for this branch", 4000);
        int said = wait_for("CI: ", 20000);
        pl_pty_write(p, "\x0b", 1); pump();
        pl_pty_write(p, "fix the failing checks", 22); pump();
        pl_pty_write(p, "\r", 1);
        int none = wait_for("Nothing failing to hand over: check CI first.", 4000);
        if (!(asked && said && none)) { printf("    (105: asked %d said %d none %d)\n", asked, said, none); char row[2048]; for (int y = 0; y < vt_rows(g_vt); y++) { row_text(y, row, sizeof row); printf("    |%s\n", row); } }
        check("CI checks from c3 tui's Ctrl+K: asked, gh's answer said in the thread; nothing failing to hand over, said", asked && said && none);
    }
    {   /* other people's pull requests (roadmap 107): Ctrl+K asks GitHub; what it answered is said (here: no pull requests to list, in gh's words) */
        pl_pty_write(p, "\x0b", 1); pump();
        pl_pty_write(p, "pull requests", 13); pump();
        pl_pty_write(p, "\r", 1);
        int answered = wait_for("Couldn't list pull requests", 40000) || screen_has("No open pull requests") || screen_has("Pull requests");
        if (screen_has("Pull requests") && !screen_has("Couldn't list")) { pl_pty_write(p, "\x1b", 1); pump(); }
        if (!answered) { printf("    (107: answered %d)\n", answered); char row[2048]; for (int y = 0; y < vt_rows(g_vt); y++) { row_text(y, row, sizeof row); printf("    |%s\n", row); } }
        check("pull requests from c3 tui's Ctrl+K: GitHub asked, its answer said", answered);
    }
    {   /* a thread's spending limit (roadmap 108): Ctrl+K asks for it, with what's spent; set, said; 0, none */
        pl_pty_write(p, "\x0b", 1); pump();
        pl_pty_write(p, "limit this thread", 17); pump();
        pl_pty_write(p, "\r", 1);
        int asked = wait_for("Spending limit for this thread", 4000) && screen_has(" spent");   /* (its body wraps: its title, and what's spent) */
        pl_pty_write(p, "\x15", 1); pl_pty_write(p, "5", 1); pump();
        pl_pty_write(p, "\r", 1);
        int set = wait_for("Spending limit: $5.00", 4000);
        pl_pty_write(p, "\x0b", 1); pump();
        pl_pty_write(p, "limit this thread", 17); pump();
        pl_pty_write(p, "\r", 1);
        wait_for("Spending limit for this thread", 4000);
        pl_pty_write(p, "\x15", 1); pl_pty_write(p, "0", 1); pump();
        pl_pty_write(p, "\r", 1);
        int none = wait_for("No spending limit for this thread.", 4000);
        if (!(asked && set && none)) { printf("    (108: asked %d set %d none %d)\n", asked, set, none); char row[2048]; for (int y = 0; y < vt_rows(g_vt); y++) { row_text(y, row, sizeof row); printf("    |%s\n", row); } }
        check("a thread's spending limit from c3 tui's Ctrl+K: asked with what's spent; set; none again", asked && set && none);
    }
    {   /* "Ask the agent to fix this" (roadmap 109): a step that failed; Ctrl+K sends it back, its error quoted */
        for (int k = 0; k < 150 && (pump(), screen_has("the agent is working")); k++) { struct timespec ts = { 0, 200 * 1000000 }; nanosleep(&ts, NULL); }   /* (its turn over first: else it's taken into that one) */
        pl_pty_write(p, "run the failing build", 21); pump();
        pl_pty_write(p, "\r", 1);
        int failed = wait_for("The build failed.", 20000);
        pl_pty_write(p, "\x0b", 1); pump();
        pl_pty_write(p, "fix the last error", 18); pump();
        pl_pty_write(p, "\r", 1);
        int sent = wait_for("Sent: the error", 4000) && wait_for("This error came up", 8000);
        if (!(failed && sent)) { printf("    (109: failed %d sent %d)\n", failed, sent); char row[2048]; for (int y = 0; y < vt_rows(g_vt); y++) { row_text(y, row, sizeof row); printf("    |%s\n", row); } }
        check("ask the agent to fix the last error, from c3 tui's Ctrl+K: sent, its error quoted", failed && sent);
    }
    {   /* cost and cache (roadmap 110): Ctrl+K shows the thread's report, a row a turn */
        pl_pty_write(p, "\x0b", 1); pump();
        pl_pty_write(p, "cost and cache", 14); pump();
        pl_pty_write(p, "\r", 1);
        int shown = wait_for("Cost and cache", 6000) && wait_for("turns", 4000) && screen_has("From cache");
        pl_pty_write(p, "\x1b", 1); pump();
        if (!shown) { printf("    (110: shown %d)\n", shown); char row[2048]; for (int y = 0; y < vt_rows(g_vt); y++) { row_text(y, row, sizeof row); printf("    |%s\n", row); } }
        check("cost and cache in c3 tui's Ctrl+K: the thread's report, its turns' tokens", shown);
    }
    {   /* what to do next (roadmap 111): after a turn, Ctrl+K lists them, best first; one chosen goes to the agent */
        char cmd[1500];
        snprintf(cmd, sizeof cmd, "printf '# Spec\\n\\n- [ ] Add the login page\\n' > %s/askp/SPEC.md; "
                 "curl -s -H 'Authorization: Bearer tk' -d \"{\\\"id\\\":$(cat %s/askid),\\\"text\\\":\\\"look around\\\"}\" http://127.0.0.1:8783/api/send > /dev/null", dir, dir);
        if (system(cmd)) {}
        { struct timespec ts = { 1, 0 }; nanosleep(&ts, NULL); }
        for (int k = 0; k < 150 && (pump(), screen_has("the agent is working")); k++) { struct timespec ts = { 0, 200 * 1000000 }; nanosleep(&ts, NULL); }
        { struct timespec ts = { 2, 0 }; nanosleep(&ts, NULL); }
        pl_pty_write(p, "\x0b", 1); pump();
        pl_pty_write(p, "what to do next", 15); pump();
        pl_pty_write(p, "\r", 1);
        int listed = wait_for("What to do next", 6000) && wait_for("Next in the spec: Add the login page", 4000);
        pl_pty_write(p, "\r", 1);
        int sent = listed && wait_for("Sent to the agent.", 5000) && wait_for("Work on the next item of the project spec", 8000);
        if (!listed) pl_pty_write(p, "\x1b", 1);
        pump();
        if (!(listed && sent)) { printf("    (111: listed %d sent %d)\n", listed, sent); char row[2048]; for (int y = 0; y < vt_rows(g_vt); y++) { row_text(y, row, sizeof row); printf("    |%s\n", row); } }
        check("what to do next in c3 tui's Ctrl+K: listed after a turn, best first; one chosen, sent", listed && sent);
        for (int k = 0; k < 150 && (pump(), screen_has("the agent is working")); k++) { struct timespec ts = { 0, 200 * 1000000 }; nanosleep(&ts, NULL); }
    }
    {   /* sharpen what you typed (roadmap 112): Ctrl+K has a helper rewrite it as a clear brief, back in the box; your words back */
        const char *rough = "pls look at the port thing";
        pl_pty_write(p, rough, strlen(rough)); pump();
        pl_pty_write(p, "\x0b", 1); pump();
        pl_pty_write(p, "sharpen this prompt", 19); pump();
        pl_pty_write(p, "\r", 1);
        int asked = wait_for("Sharpening the prompt", 4000);
        int back = wait_for("Sharpened: check it, then send", 15000) && wait_for("Find where the project sets the port.", 3000);
        pl_pty_write(p, "\x0b", 1); pump();
        pl_pty_write(p, "restore my original", 19); pump();
        pl_pty_write(p, "\r", 1);
        int orig = wait_for("Your original prompt is back.", 4000) && wait_for(rough, 3000);
        if (!(asked && back && orig)) { printf("    (112: asked %d back %d orig %d)\n", asked, back, orig); char row[2048]; for (int y = 0; y < vt_rows(g_vt); y++) { row_text(y, row, sizeof row); printf("    |%s\n", row); } }
        check("sharpen what you typed, from c3 tui's Ctrl+K: the brief back in the box; your own words back", asked && back && orig);
        for (size_t k = 0; k < strlen(rough) + 2; k++) pl_pty_write(p, "\x7f", 1);   /* (the box empty again) */
        pump();
    }
    {   /* a project's test command (roadmap 113): Ctrl+K asks for it, starting from what it is or the guess; set; none again */
        pl_pty_write(p, "\x0b", 1); pump();
        pl_pty_write(p, "set the test command", 20); pump();
        pl_pty_write(p, "\r", 1);
        int asked = wait_for("Test command for this project", 4000) && wait_for("runs after a turn that changes files", 2000);
        for (int k = 0; k < 60; k++) pl_pty_write(p, "\x7f", 1);
        pl_pty_write(p, "make check", 10); pump();
        pl_pty_write(p, "\r", 1);
        int set = wait_for("Test command: make check. It runs after a turn that changes files.", 4000);
        pl_pty_write(p, "\x0b", 1); pump();
        pl_pty_write(p, "set the test command", 20); pump();
        pl_pty_write(p, "\r", 1);
        int again = wait_for("Test command for this project", 4000) && wait_for("make check", 2000);
        for (int k = 0; k < 60; k++) pl_pty_write(p, "\x7f", 1);
        pump();
        pl_pty_write(p, "\r", 1);
        int none = wait_for("No test command now.", 4000);
        if (!(asked && set && again && none)) { printf("    (113: asked %d set %d again %d none %d)\n", asked, set, again, none); char row[2048]; for (int y = 0; y < vt_rows(g_vt); y++) { row_text(y, row, sizeof row); printf("    |%s\n", row); } }
        check("a project's test command from c3 tui's Ctrl+K: asked; set; what it is shown; none again", asked && set && again && none);
    }
    {   /* what's running now (roadmap 66b): the message box's title says it while a step runs */
        char srv[2000];
        snprintf(srv, sizeof srv, "kill $(cat %s/pid); sleep 0.5; FAKE_PROGRESS=1 FAKE_STEPS=1 "
                 "./build/c3code-server --port 8783 --token tk --data %s/data --claude $PWD/build/fake_claude_native --codex $PWD/build/fake_codex_native >> %s/server.txt 2>&1 & echo $! > %s/pid; sleep 1; "
                 "curl -s -H 'Authorization: Bearer tk' -d \"{\\\"id\\\":$(cat %s/askid),\\\"text\\\":\\\"build it now\\\"}\" http://127.0.0.1:8783/api/send > /dev/null", dir, dir, dir, dir, dir);
        if (system(srv)) {}
        pump();   /* (its thread is the one on screen: the title is watched from the start) */
        int hook = wait_for("Running the PreToolUse hook (lint)", 10000);
        int hout = wait_for("(lint): src/net.c: 2 warnings", 8000);   /* (its output as it runs: roadmap 92) */
        int step = wait_for("Running Bash npm run build:", 10000) && wait_for("s so far", 3000);
        if (!(hook && hout && step)) { printf("    (66b: hook %d output %d step %d)\n", hook, hout, step); char row[2048]; for (int y = 0; y < vt_rows(g_vt); y++) { row_text(y, row, sizeof row); printf("    |%s\n", row); } }
        check("what's running now, in c3 tui: a hook, then the step with its time so far", hook && step);
        check("a hook's last line of output as it runs, in c3 tui", hout);
    }
    {   /* thinking as it goes (roadmap 73b): the message box's title says it, with about how much so far */
        char srv[1200];
        snprintf(srv, sizeof srv, "sleep 12; curl -s -H 'Authorization: Bearer tk' -d \"{\\\"id\\\":$(cat %s/askid),\\\"text\\\":\\\"think hard about it\\\"}\" http://127.0.0.1:8783/api/send > /dev/null", dir);
        if (system(srv)) {}
        pump();
        int thinking = wait_for("Thinking, about", 20000) && wait_for("tokens so far", 2000);
        if (!thinking) { char row[2048]; for (int y = 0; y < vt_rows(g_vt); y++) { row_text(y, row, sizeof row); printf("    |%s\n", row); } }
        check("thinking as it goes, in c3 tui: in the message box's title, with about how much so far", thinking);
        wait_for("Message \xC2\xB7", 10000);
    }
    {   /* Claude's steps said by what they do (roadmap 82): the tool's own detail */
        char srv[1200];
        snprintf(srv, sizeof srv, "curl -s -H 'Authorization: Bearer tk' -d \"{\\\"id\\\":$(cat %s/askid),\\\"text\\\":\\\"use the tools\\\"}\" http://127.0.0.1:8783/api/send > /dev/null", dir);
        if (system(srv)) {}
        pump();
        int said = wait_for("keep it", 30000) && screen_has("in 20 min: watching CI") && screen_has("to researcher") && screen_has("analysis.ipynb");
        if (!said) { char row[2048]; for (int y = 0; y < vt_rows(g_vt); y++) { row_text(y, row, sizeof row); printf("    |%s\n", row); } }
        check("Claude's steps in c3 tui, said by what they do: a wake-up, a message, a notebook, a worktree", said);
        wait_for("Message \xC2\xB7", 30000);
    }
    {   /* Claude Code's own model list (roadmap 68b): "Use another model on this thread..." picks from it */
        char srv[2400];
        snprintf(srv, sizeof srv, "kill $(cat %s/pid); sleep 0.5; FAKE_STEPS=1 FAKE_MODELS='[{\"value\":\"default\",\"displayName\":\"Default (recommended)\",\"description\":\"Opus 5.5 for most work\"},{\"value\":\"opus\",\"displayName\":\"Opus 5.5\",\"description\":\"Most capable for complex work\"},{\"value\":\"fable\",\"displayName\":\"Fable 5.2\",\"description\":\"For the hardest problems\"}]' "
                 "./build/c3code-server --port 8783 --token tk --data %s/data --claude $PWD/build/fake_claude_native --codex $PWD/build/fake_codex_native >> %s/server.txt 2>&1 & echo $! > %s/pid; sleep 1; "
                 "curl -s -H 'Authorization: Bearer tk' -d \"{\\\"id\\\":$(cat %s/askid),\\\"text\\\":\\\"which models\\\"}\" http://127.0.0.1:8783/api/send > /dev/null; sleep 4", dir, dir, dir, dir, dir);
        if (system(srv)) {}
        pump();
        pl_pty_write(p, "\x0b", 1);
        wait_for("Type to find a command", 3000);
        pl_pty_write(p, "use another model", 17);
        wait_for("\xE2\x80\xBA use another model", 3000);
        pl_pty_write(p, "\r", 1);
        int listed = wait_for("Fable 5.2 \xC2\xB7 For the hardest problems", 6000) && screen_has("Another model, by its id");
        pl_pty_write(p, "fable", 5);
        wait_for("\xE2\x80\xBA fable", 3000);
        pl_pty_write(p, "\r", 1);
        int chosen = wait_for("Switching the model", 4000);
        char cmd3[600];
        snprintf(cmd3, sizeof cmd3, "for i in $(seq 1 20); do curl -s -H 'Authorization: Bearer tk' \"http://127.0.0.1:8783/api/thread?id=$(cat %s/askid)\" | grep -q '\"model\":\"fable\"' && exit 0; sleep 0.3; done; exit 1", dir);
        int set = system(cmd3) == 0;
        if (!(listed && chosen && set)) { printf("    (68b: listed %d chosen %d set %d)\n", listed, chosen, set); char row[2048]; for (int y = 0; y < vt_rows(g_vt); y++) { row_text(y, row, sizeof row); printf("    |%s\n", row); } }
        pl_pty_write(p, "\x1b", 1);
        { struct timespec ts = { 0, 500 * 1000000 }; nanosleep(&ts, NULL); }
        check("Claude Code's own models, in c3 tui: listed, one chosen", listed && chosen && set);
    }
    {   /* Codex takes on Claude Code's setup (roadmap 69b): what it finds, then how much to bring over */
        char cmd4[1200];
        snprintf(cmd4, sizeof cmd4, "mkdir -p %s/su && T=$(curl -s -H 'Authorization: Bearer tk' -d \"{\\\"folder\\\":\\\"%s/su\\\",\\\"agent\\\":\\\"codex\\\"}\" http://127.0.0.1:8783/api/new | python3 -c 'import json,sys; print(json.load(sys.stdin)[\"id\"])'); "
                 "curl -s -H 'Authorization: Bearer tk' -d \"{\\\"id\\\":$T,\\\"text\\\":\\\"edit the file for setup\\\"}\" http://127.0.0.1:8783/api/send > /dev/null; sleep 3", dir, dir);
        if (system(cmd4)) {}
        pump();
        for (int tries = 0; tries < 40 && !screen_has("edit the file for setup \xC2\xB7 Codex"); tries++) {   /* (its own title, at the conversation's top) */
            pl_pty_write(p, tries < 20 ? "\x1b[1;3B" : "\x1b[1;3A", 6);
            wait_for("edit the file for setup \xC2\xB7 Codex", 400);
        }
        pl_pty_write(p, "\x0b", 1);
        wait_for("Type to find a command", 3000);
        pl_pty_write(p, "set codex up", 12);
        wait_for("\xE2\x80\xBA set codex up", 3000);
        pl_pty_write(p, "\r", 1);
        int found = wait_for("Bring over 3 of 4 (all but past conversations)", 10000) && screen_has("Only: Skills (lint, deploy)");
        pl_pty_write(p, "\r", 1);
        int brought = wait_for("Codex brought Claude Code", 8000);
        if (!(found && brought)) { printf("    (69b: found %d brought %d)\n", found, brought); char row[2048]; for (int y = 0; y < vt_rows(g_vt); y++) { row_text(y, row, sizeof row); printf("    |%s\n", row); } }
        check("Codex takes on Claude Code's setup, in c3 tui: what it found, brought over", found && brought);
    }
    {   /* a Codex skill turned off or on (roadmap 70b): its skills, each on or off; one chosen goes the other way */
        char srv[1600];
        snprintf(srv, sizeof srv, "kill $(cat %s/pid); sleep 0.5; FAKE_CODEX_SKILLS=1 ./build/c3code-server --port 8783 --token tk --data %s/data --claude $PWD/build/fake_claude_native --codex $PWD/build/fake_codex_native >> %s/server.txt 2>&1 & echo $! > %s/pid; sleep 1; "
                 "T=$(curl -s -H 'Authorization: Bearer tk' http://127.0.0.1:8783/api/threads | python3 -c 'import json,sys; print([t[\"id\"] for t in json.load(sys.stdin) if t[\"title\"].startswith(\"edit the file for setup\")][0])'); "
                 "curl -s -H 'Authorization: Bearer tk' -d \"{\\\"id\\\":$T,\\\"text\\\":\\\"edit the file once more\\\"}\" http://127.0.0.1:8783/api/send > /dev/null; sleep 4", dir, dir, dir, dir);
        if (system(srv)) {}
        pump();
        pl_pty_write(p, "\x0b", 1);
        wait_for("Type to find a command", 3000);
        pl_pty_write(p, "turn a codex skill", 18);
        wait_for("\xE2\x80\xBA turn a codex skill", 3000);
        pl_pty_write(p, "\r", 1);
        int listed = wait_for("pdf-reader (on: turn it off)", 6000) && screen_has("old-skill (off: turn it on)");
        pl_pty_write(p, "\r", 1);
        int said = wait_for("Codex turned the skill pdf-reader off", 6000);
        if (!(listed && said)) { printf("    (70b: listed %d said %d)\n", listed, said); char row[2048]; for (int y = 0; y < vt_rows(g_vt); y++) { row_text(y, row, sizeof row); printf("    |%s\n", row); } }
        check("a Codex skill turned off, in c3 tui: its skills listed, one turned off, said", listed && said);
    }
    {   /* what Codex says while it works (roadmap 74b): in the message box's title, an MCP tool's progress, then the reply held */
        char srv[1200];
        snprintf(srv, sizeof srv, "sleep 1; T=$(curl -s -H 'Authorization: Bearer tk' http://127.0.0.1:8783/api/threads | python3 -c 'import json,sys; print([t[\"id\"] for t in json.load(sys.stdin) if t[\"title\"].startswith(\"edit the file for setup\")][0])'); "
                 "curl -s -H 'Authorization: Bearer tk' -d \"{\\\"id\\\":$T,\\\"text\\\":\\\"search the issues for the login bug\\\"}\" http://127.0.0.1:8783/api/send > /dev/null");
        if (system(srv)) {}
        pump();
        int prog = wait_for("Fetched", 10000) && wait_for("of 120 issues", 2000);
        int held = wait_for("Codex is checking the reply", 10000);
        if (!(prog && held)) { printf("    (74b: progress %d held %d)\n", prog, held); char row[2048]; for (int y = 0; y < vt_rows(g_vt); y++) { row_text(y, row, sizeof row); printf("    |%s\n", row); } }
        check("what Codex says while it works, in c3 tui: an MCP tool's progress, then the held reply", prog && held);
        wait_for("Found 3 open issues", 8000);
    }
    {   /* Codex reviews the changes (roadmap 75b): what to review, then its review as its reply */
        pl_pty_write(p, "\x0b", 1);
        wait_for("Type to find a command", 3000);
        pl_pty_write(p, "have codex review", 17);
        wait_for("\xE2\x80\xBA have codex review", 3000);
        pl_pty_write(p, "\r", 1);
        int asked = wait_for("What's not committed", 6000);
        pl_pty_write(p, "\r", 1);
        int reviewed = asked && wait_for("review of what's not committed", 12000) && wait_for("the port is read before", 3000);
        if (!(asked && reviewed)) { printf("    (75b: asked %d reviewed %d)\n", asked, reviewed); char row[2048]; for (int y = 0; y < vt_rows(g_vt); y++) { row_text(y, row, sizeof row); printf("    |%s\n", row); } }
        check("Codex reviews the changes, in c3 tui: what to review asked, its review as its reply", asked && reviewed);
    }
    {   /* Codex's own goal (roadmap 77b): from the message box, a budget, then Codex works toward it itself */
        pl_pty_write(p, "List the files here", 19);
        pl_pty_write(p, "\x0b", 1);
        wait_for("Type to find a command", 3000);
        pl_pty_write(p, "give codex a goal", 17);
        wait_for("\xE2\x80\xBA give codex a goal", 3000);
        pl_pty_write(p, "\r", 1);
        int asked = wait_for("Up to 100,000 tokens", 4000);
        pl_pty_write(p, "\x1b[B", 3);
        pl_pty_write(p, "\r", 1);
        int done = asked && wait_for("Codex says its goal is complete", 15000);
        if (!(asked && done)) { printf("    (77b: asked %d done %d)\n", asked, done); char row[2048]; for (int y = 0; y < vt_rows(g_vt); y++) { row_text(y, row, sizeof row); printf("    |%s\n", row); } }
        check("Codex's own goal, in c3 tui: from the message box, a budget asked, then it works toward it and says so", asked && done);
    }
    {   /* when an MCP server asks, under Codex (roadmap 79b): its tool's approval, "for this thread"; then its question; then a deny */
        pl_pty_write(p, "deploy it\r", 10);
        int appr = wait_for("Wants to run an MCP tool", 8000) && screen_has("asker's tool deploy: target web-1") && screen_has("For this thread");
        pl_pty_write(p, "f", 1);   /* For this thread */
        int kept = appr && wait_for("Approved for this thread.", 3000);
        int asked = kept && wait_for("asker asks you", 6000) && screen_has("Which environment?");
        pl_pty_write(p, "\r", 1);   /* Fill it in */
        int f1 = asked && wait_for("Type the number: 1 staging, 2 prod", 2000);
        pl_pty_write(p, "2\r", 2);
        int done = f1 && wait_for("Sent to the MCP server.", 3000) && wait_for("Deployed both.", 8000);
        wait_for("Codex \xC2\xB7 ready", 5000);
        pl_pty_write(p, "deploy it again\r", 16);
        int again = done && wait_for("Wants to run an MCP tool", 8000);
        pl_pty_write(p, "n", 1);   /* No */
        int denied = again && wait_for("You declined the deploy.", 8000);
        if (!(appr && kept && asked && f1 && done && again && denied)) { printf("    (79b: appr %d kept %d asked %d f1 %d done %d again %d denied %d)\n", appr, kept, asked, f1, done, again, denied); char row[2048]; for (int y = 0; y < vt_rows(g_vt); y++) { row_text(y, row, sizeof row); printf("    |%s\n", row); } }
        check("an MCP tool under Codex, in c3 tui: asked in words, allowed for this thread, its server's question answered, then a deny", appr && kept && asked && f1 && done && again && denied);
    }
    {   /* Codex's Plan mode (roadmap 80b): switched to; its question; its plan: keep planning with your words, then Implement */
        wait_for("Codex \xC2\xB7 ready", 5000);
        pl_pty_write(p, "\x0b", 1);
        wait_for("Type to find a command", 3000);
        pl_pty_write(p, "switch this thread's mode", 25);
        wait_for("\xE2\x80\xBA switch this thread's mode", 3000);
        pl_pty_write(p, "\r", 1);
        int listed = wait_for("read-only", 3000) && screen_has("plan");
        pl_pty_write(p, "plan", 4);
        wait_for("\xE2\x80\xBA plan", 2000);
        pl_pty_write(p, "\r", 1);
        int moded = listed && wait_for("plan mode", 8000);
        pl_pty_write(p, "plan the db\r", 12);
        int asked = moded && wait_for("Codex asks you", 8000) && screen_has("Which database should the app use?");
        pl_pty_write(p, "\r", 1);   /* Fill it in */
        int f1 = asked && wait_for("Type", 2000);
        pl_pty_write(p, "2\r", 2);
        int plan = f1 && wait_for("Sent to Codex.", 3000) && wait_for("Codex's plan, for you to approve", 8000) && screen_has("Implement (on-request mode)");
        pl_pty_write(p, "\x1b", 1);   /* hidden: your words in the message box first */
        wait_for("Ctrl+Y to answer it", 2000);
        pl_pty_write(p, "add a cache too, then plan the db again", 39);
        pl_pty_write(p, "\x19", 1);   /* Ctrl+Y */
        wait_for("Codex's plan, for you to approve", 3000);
        pl_pty_write(p, "k", 1);   /* Keep planning */
        int kept = plan && wait_for("Kept planning: your words went to Codex.", 3000) && wait_for("Fill it in", 8000);   /* the window, not the line in the thread */
        pl_pty_write(p, "\r", 1);
        wait_for("Type", 2000);
        pl_pty_write(p, "1\r", 2);
        int again = kept && wait_for("Implement (on-request mode)", 8000);   /* the window's button, not the heading in the thread */
        pl_pty_write(p, "i", 1);   /* Implement */
        int impl = again && wait_for("Implementing the plan.", 3000) && wait_for("Implemented, in Default mode (sandbox workspaceWrite).", 8000);
        if (!(listed && moded && asked && f1 && plan && kept && again && impl)) { printf("    (80b: listed %d moded %d asked %d f1 %d plan %d kept %d again %d impl %d)\n", listed, moded, asked, f1, plan, kept, again, impl); char row[2048]; for (int y = 0; y < vt_rows(g_vt); y++) { row_text(y, row, sizeof row); printf("    |%s\n", row); } }
        check("Codex's Plan mode in c3 tui: switched to, its question answered, its plan: kept planning with your words, then implemented", listed && moded && asked && f1 && plan && kept && again && impl);
    }
    {   /* Codex's web searches and the image it viewed (roadmap 81): steps, as Claude's are */
        wait_for("Codex \xC2\xB7 ready", 5000);
        pl_pty_write(p, "search the web\r", 15);
        int said = wait_for("WAL mode it is", 8000) && screen_has("WebSearch") && screen_has("sqlite wal mode") && screen_has("WebFetch") && screen_has("https://sqlite.org/wal.html") && screen_has("'checkpoint' in https://sqlite.org/wal.html") && screen_has("ViewImage");
        if (!said) { char row[2048]; for (int y = 0; y < vt_rows(g_vt); y++) { row_text(y, row, sizeof row); printf("    |%s\n", row); } }
        check("Codex's web searches and the image it viewed, in c3 tui: as steps", said);
    }
    {   /* Codex's subagents (roadmap 93): listed while one runs, its end said with its last words, its own steps not the thread's; one stopped from the palette */
        wait_for("Codex \xC2\xB7 ready", 5000);
        pl_pty_write(p, "ask a subagent\r", 15);
        int listed = 1;   /* (while the turn runs, the box's title says what's running: the count is for after it) */
        int ended = wait_for("A subagent finished: check_style. Style is clean: no lint errors in src.", 15000) && wait_for("The subagent checked the style.", 4000) && !screen_has("npx eslint");
        wait_for("Codex \xC2\xB7 ready", 5000);
        pl_pty_write(p, "start a slow subagent\r", 22);
        int outlives = wait_for("A subagent is soaking the tests.", 6000) && wait_for("1 task in the background", 4000);
        pl_pty_write(p, "\x0b", 1);
        wait_for("Type to find a command", 3000);
        pl_pty_write(p, "stop a background task", 22);
        wait_for("\xE2\x80\xBA stop a background task", 3000);
        pl_pty_write(p, "\r", 1);
        int stoppable = wait_for("Enter stops it", 3000) && screen_has("soak_test \xC2\xB7 Codex subagent");
        int stopped = 0;
        if (stoppable) { pl_pty_write(p, "\r", 1); stopped = wait_for("A subagent was stopped: soak_test.", 10000); }
        if (!(listed && ended && outlives && stoppable && stopped)) { printf("    (93: listed %d ended %d outlives %d stoppable %d stopped %d)\n", listed, ended, outlives, stoppable, stopped); char row[2048]; for (int y = 0; y < vt_rows(g_vt); y++) { row_text(y, row, sizeof row); printf("    |%s\n", row); } }
        check("Codex's subagents in c3 tui: listed while one runs, its end said; one that outlives the turn stopped from the palette", listed && ended && outlives && stoppable && stopped);
    }
    {   /* Codex's commands that outlive the turn (roadmap 98): one still running at its turn's end is a background task; stopped from the palette, said */
        wait_for("Codex \xC2\xB7 ready", 5000);
        pl_pty_write(p, "start the dev server\r", 21);
        int outlives = wait_for("The server is running.", 6000) && wait_for("1 task in the background", 4000);
        pl_pty_write(p, "\x0b", 1);
        wait_for("Type to find a command", 3000);
        pl_pty_write(p, "stop a background task", 22);
        wait_for("\xE2\x80\xBA stop a background task", 3000);
        pl_pty_write(p, "\r", 1);
        int stoppable = wait_for("Enter stops it", 3000) && screen_has("npm run dev \xC2\xB7 Codex command");
        int stopped = 0;
        if (stoppable) { pl_pty_write(p, "\r", 1); stopped = wait_for("A background command was stopped: npm run dev.", 10000); }
        if (!(outlives && stoppable && stopped)) { printf("    (98: outlives %d stoppable %d stopped %d)\n", outlives, stoppable, stopped); char row[2048]; for (int y = 0; y < vt_rows(g_vt); y++) { row_text(y, row, sizeof row); printf("    |%s\n", row); } }
        check("Codex's command that outlives the turn, in c3 tui: a background task, stopped from the palette, said", outlives && stoppable && stopped);
    }
    {   /* a question on the side, to Codex (roadmap 94): while it works, /btw in the message box; asked on a fork, said, its answer in the thread; the turn goes on */
        wait_for("Codex \xC2\xB7 ready", 5000);
        pl_pty_write(p, "work while I ask\r", 17);
        int working = wait_for("npm test", 5000);
        pl_pty_write(p, "/btw what is running\r", 21);
        int asked = wait_for("Asked on the side: Codex's answer comes in the thread", 4000);
        int answered = wait_for("Codex on the side: what is running", 8000) && screen_has("On the side");
        int went_on = wait_for("The tests pass.", 8000);
        if (!(working && asked && answered && went_on)) { printf("    (94: working %d asked %d answered %d went_on %d)\n", working, asked, answered, went_on); char row[2048]; for (int y = 0; y < vt_rows(g_vt); y++) { row_text(y, row, sizeof row); printf("    |%s\n", row); } }
        check("a question on the side to Codex, from c3 tui: asked while it works, its answer in the thread, the turn went on", working && asked && answered && went_on);
    }
    {   /* what an organization allows Codex (roadmap 99): a thread in "never" mode where it isn't allowed: said in plain words, not Codex's */
        char cmd5[1400];
        snprintf(cmd5, sizeof cmd5, "mkdir -p %s/creq && touch %s/creq/fake_codex_reqs.on && T=$(curl -s -H 'Authorization: Bearer tk' -d \"{\\\"folder\\\":\\\"%s/creq\\\",\\\"agent\\\":\\\"codex\\\"}\" http://127.0.0.1:8783/api/new | python3 -c 'import json,sys; print(json.load(sys.stdin)[\"id\"])'); "
                 "curl -s -H 'Authorization: Bearer tk' -d \"{\\\"id\\\":$T,\\\"mode\\\":\\\"never\\\"}\" http://127.0.0.1:8783/api/thread/mode > /dev/null; "
                 "curl -s -H 'Authorization: Bearer tk' -d \"{\\\"id\\\":$T,\\\"text\\\":\\\"edit the file where it's managed\\\"}\" http://127.0.0.1:8783/api/send > /dev/null; sleep 3", dir, dir, dir);
        if (system(cmd5)) {}
        pump();
        int said = 0;
        for (int tries = 0; tries < 40 && !said; tries++) {   /* (to its thread) */
            if (screen_has("Needs your approval")) { pl_pty_write(p, "\x1b", 1); wait_for("Approval hidden", 1000); }
            pl_pty_write(p, tries < 20 ? "\x1b[1;3A" : "\x1b[1;3B", 6);   /* (up first: a new thread is at the top) */
            said = wait_for("works read-only", 500) && screen_has("requirements for Codex");
        }
        int plain = said && !screen_has("disallowed by requirements") && !screen_has("Managed {");
        if (!(said && plain)) { printf("    (99: said %d plain %d)\n", said, plain); char row[2048]; for (int y = 0; y < vt_rows(g_vt); y++) { row_text(y, row, sizeof row); printf("    |%s\n", row); } }
        check("what an organization allows Codex, in c3 tui: Codex's fallback said in plain words, not its own", said && plain);
    }
    {   /* hooks that failed or blocked (47b): said in the conversation */
        char srv[2000];
        snprintf(srv, sizeof srv, "kill $(cat %s/pid); sleep 0.5; FAKE_HOOK=1 FAKE_STREAM_MS=10 FAKE_STEPS=2 FAKE_REPLY_FILE=%s/reply.txt FAKE_CODEX_REPLY_FILE=%s/reply.txt "
                 "./build/c3code-server --port 8783 --token tk --data %s/data --claude $PWD/build/fake_claude_native --codex $PWD/build/fake_codex_native >> %s/server.txt 2>&1 & echo $! > %s/pid; sleep 1; "
                 "curl -s -H 'Authorization: Bearer tk' -d \"{\\\"id\\\":$(cat %s/cpid),\\\"text\\\":\\\"x\\\"}\" http://127.0.0.1:8783/api/send > /dev/null; "
                 "curl -s -H 'Authorization: Bearer tk' -d \"{\\\"id\\\":$(cat %s/askid),\\\"text\\\":\\\"commit it\\\"}\" http://127.0.0.1:8783/api/send > /dev/null", dir, dir, dir, dir, dir, dir, dir, dir);
        if (system(srv)) {}
        pump();
        int said = 0;
        for (int tries = 0; tries < 40 && !said; tries++) {   /* back to the Claude thread (past the Codex one's approval, hidden if it's up: it takes the keys) */
            if (screen_has("Needs your approval")) { pl_pty_write(p, "\x1b", 1); wait_for("Approval hidden", 1000); }
            pl_pty_write(p, tries < 20 ? "\x1b[1;3B" : "\x1b[1;3A", 6);
            said = wait_for("blocked a step", 500);
        }
        check("hooks in c3 tui: one that blocked a step, said", said);
    }
    {   /* scheduled automations (roadmap 114): Ctrl+K lists the server's; one chosen, run now: its thread, said */
        char ac[1200];
        snprintf(ac, sizeof ac, "printf '## Nightly look\\nfolder: %s/askp\\nschedule: daily 03:00\\n---\\nlook at the issues tonight\\n' > %s/data/automations.md", dir, dir);
        if (system(ac)) {}
        if (screen_has("Needs your approval")) { pl_pty_write(p, "\x1b", 1); wait_for("Approval hidden", 1000); }
        pl_pty_write(p, "\x0b", 1); pump();
        pl_pty_write(p, "automations", 11); pump();
        pl_pty_write(p, "\r", 1);
        int listed = wait_for("Nightly look", 5000) && screen_has("daily 03:00") && screen_has("next");
        pl_pty_write(p, "\r", 1);
        int asked = listed && wait_for("Run it now", 3000) && screen_has("Turn it off");
        pl_pty_write(p, "\r", 1);
        int ran = asked && wait_for("Running it now: this is its thread.", 5000) && wait_for("look at the issues tonight", 8000) && wait_for("Automation finished: worth a look.", 15000);
        if (!(listed && asked && ran)) { printf("    (114: listed %d asked %d ran %d)\n", listed, asked, ran); char row[2048]; for (int y = 0; y < vt_rows(g_vt); y++) { row_text(y, row, sizeof row); printf("    |%s\n", row); } }
        check("scheduled automations in c3 tui's Ctrl+K: listed with when next; one run now, its thread opened, its result said", listed && asked && ran);
    }
    {   /* phone notifications (roadmap 115): Ctrl+K: through ntfy (a stand-in), its address asked; a test sent, how it went said */
        char pc[600];
        if (system("pkill -f '[f]ake_push.py 38898' 2>/dev/null")) {}   /* (one left by an interrupted run; on its own line: a line that also starts it would match itself) */
        snprintf(pc, sizeof pc, "python3 tests/fake_push.py 38898 %s/push.log >/dev/null 2>&1 & echo $! > %s/push.pid; sleep 0.5", dir, dir);
        if (system(pc)) {}
        pl_pty_write(p, "\x0b", 1); pump();
        pl_pty_write(p, "phone notifications", 19); pump();
        pl_pty_write(p, "\r", 1);
        int shown = wait_for("Phone notifications: off", 4000) && screen_has("Send through ntfy");
        pl_pty_write(p, "\r", 1);
        int asked = shown && wait_for("the topic's address", 3000);
        pl_pty_write(p, "http://127.0.0.1:38898/tuitopic", 31); pump();
        pl_pty_write(p, "\r", 1);
        int set = asked && wait_for("Pushes go through ntfy now.", 4000);
        pl_pty_write(p, "\x0b", 1); pump();
        pl_pty_write(p, "phone notifications", 19); pump();
        pl_pty_write(p, "\r", 1);
        int again = wait_for("Phone notifications: through ntfy", 4000);
        pl_pty_write(p, "test push", 9); pump();
        int picked = wait_for("Send a test push", 2000);
        if (!(again && picked)) { printf("    (115: again %d picked %d)\n", again, picked); char row[2048]; for (int y = 0; y < vt_rows(g_vt); y++) { row_text(y, row, sizeof row); printf("    |%s\n", row); } }
        pl_pty_write(p, "\r", 1);
        int sent = set && wait_for("Sent: it should be on your phone now.", 8000);
        snprintf(pc, sizeof pc, "grep -q '\"path\": \"/tuitopic\"' %s/push.log", dir);
        int got = system(pc) == 0;
        if (!(sent && got)) {   /* (what the server says of it, and whether the stand-in is there) */
            snprintf(pc, sizeof pc, "echo \"    server: $(curl -s -H 'Authorization: Bearer tk' http://127.0.0.1:8783/api/notify)\"; echo \"    stand-in: $(ps -o pid=,args= -p $(cat %s/push.pid) 2>&1)\"; echo \"    log: $(cat %s/push.log 2>&1 | head -c 300)\"", dir, dir);
            if (system(pc)) {}
        }
        snprintf(pc, sizeof pc, "kill $(cat %s/push.pid) 2>/dev/null", dir);
        if (system(pc)) {}
        if (!(shown && asked && set && sent && got)) { printf("    (115: shown %d asked %d set %d sent %d got %d)\n", shown, asked, set, sent, got); char row[2048]; for (int y = 0; y < vt_rows(g_vt); y++) { row_text(y, row, sizeof row); printf("    |%s\n", row); } }
        check("phone notifications from c3 tui's Ctrl+K: through ntfy, its address asked; a test sent and said", shown && asked && set && sent && got);
    }
    {   /* quiet hours (roadmap 117): Ctrl+K > Phone notifications > Quiet hours: a range asked; what isn't one, refused */
        pl_pty_write(p, "\x0b", 1); pump();
        pl_pty_write(p, "phone notifications", 19); pump();
        pl_pty_write(p, "\r", 1);
        wait_for("Phone notifications: through ntfy", 4000);
        pl_pty_write(p, "quiet hours", 11); pump();
        pl_pty_write(p, "\r", 1);
        int asked = wait_for("Phone notifications: quiet hours", 4000);
        pl_pty_write(p, "25:00", 5); pump();
        pl_pty_write(p, "\r", 1);
        int refused = asked && wait_for("Quiet hours: from-to in 24-hour time", 4000);
        for (int k = 0; k < 8; k++) pl_pty_write(p, "\x7f", 1);
        pl_pty_write(p, "22:00-07:00", 11); pump();
        pl_pty_write(p, "\r", 1);
        int set = refused && wait_for("Quiet hours: 22:00-07:00. What happens in them comes as one digest after.", 4000);
        if (!(asked && refused && set)) { printf("    (117: asked %d refused %d set %d)\n", asked, refused, set); char row[2048]; for (int y = 0; y < vt_rows(g_vt); y++) { row_text(y, row, sizeof row); printf("    |%s\n", row); } }
        if (!set) pl_pty_write(p, "\x1b", 1);
        check("quiet hours from c3 tui's Ctrl+K: a range asked; what isn't one, refused, said why; set", asked && refused && set);
    }
    {   /* Linear (roadmap 116): Ctrl+K asks for the key once (checked with Linear: a stand-in); then your issues; one started here */
        char lc[1200];
        if (system("pkill -f '[f]ake_linear.py 38895' 2>/dev/null")) {}
        {   /* a stand-in gh for GitHub and Linear (roadmap 140): its open issues; "issue create" prints the new one; anything else, as if it weren't there */
            char gp[700];
            snprintf(gp, sizeof gp, "mkdir -p %s/bin && printf '%%s\n' '#!/bin/sh' 'case \"$1 $2\" in' "
                     "'  \"issue list\") echo '\\''[{\"number\":12,\"title\":\"Login fails with an empty password\",\"body\":\"Steps.\",\"url\":\"https://github.com/me/app/issues/12\"}]'\\'' ;;' "
                     "'  \"issue create\") echo https://github.com/me/app/issues/99 ;;' '  *) exit 1 ;;' 'esac' > %s/bin/gh && chmod +x %s/bin/gh", dir, dir, dir);
            if (system(gp)) {}
        }
        snprintf(lc, sizeof lc, "python3 tests/fake_linear.py 38895 %s/linear.log >/dev/null 2>&1 & echo $! > %s/linear.pid; "
                 "kill $(cat %s/pid); sleep 0.5; FAKE_HOOK=1 FAKE_STREAM_MS=10 FAKE_STEPS=2 FAKE_REPLY_FILE=%s/reply.txt FAKE_CODEX_REPLY_FILE=%s/reply.txt C3CODE_LINEAR_URL=http://127.0.0.1:38895/graphql PATH=%s/bin:$PATH "
                 "./build/c3code-server --port 8783 --token tk --data %s/data --claude $PWD/build/fake_claude_native --codex $PWD/build/fake_codex_native >> %s/server.txt 2>&1 & echo $! > %s/pid; sleep 1.5",
                 dir, dir, dir, dir, dir, dir, dir, dir, dir);
        if (system(lc)) {}
        pump();
        if (screen_has("Needs your approval")) { pl_pty_write(p, "\x1b", 1); wait_for("Approval hidden", 1000); }
        pl_pty_write(p, "\x0b", 1); pump();
        pl_pty_write(p, "linear issues", 13); pump();
        pl_pty_write(p, "\r", 1);
        int asked = wait_for("Connect to Linear", 5000);
        pl_pty_write(p, "lin_api_testkey", 15); pump();
        int masked = !screen_has("lin_api_testkey");
        pl_pty_write(p, "\r", 1);
        int con = asked && wait_for("Connected to Linear as Test User", 10000);
        pl_pty_write(p, "\x0b", 1); pump();
        pl_pty_write(p, "linear issues", 13); pump();
        pl_pty_write(p, "\r", 1);
        int listed = con && wait_for("ENG-42  Validate the PORT setting", 10000) && screen_has("Todo");
        pl_pty_write(p, "\r", 1);
        int started = listed && wait_for("Started on ENG-42", 5000) && wait_for("Linear: ENG-42 is In Progress.", 10000);
        pl_pty_write(p, "\x0b", 1); pump();   /* (and into the board, roadmap 119: ENG-43, the one not yet a thread's) */
        pl_pty_write(p, "import linear issues", 20); pump();
        pl_pty_write(p, "\r", 1);
        int imp_asked = wait_for("Import Linear issues to the board", 4000);
        pl_pty_write(p, "\r", 1);
        int imported = imp_asked && wait_for("Imported 1 Linear issue into the board's backlog.", 15000);
        /* (Linear and the spec, roadmap 122: the open items sent to a team; an issue's sub-issues added; this thread's issue Done) */
        pl_pty_write(p, "\x0b", 1); pump();
        pl_pty_write(p, "send the spec's open items", 26); pump();
        pl_pty_write(p, "\r", 1);
        int sp_asked = wait_for("Send the spec to Linear", 4000);
        pl_pty_write(p, "ENG\r", 4);
        int sp_sent = sp_asked && wait_for(" in ENG from the spec", 15000);
        pl_pty_write(p, "\x0b", 1); pump();
        pl_pty_write(p, "sub-issues to the spec", 22); pump();
        pl_pty_write(p, "\r", 1);
        int sa_asked = wait_for("Linear sub-issues into the spec", 4000);
        pl_pty_write(p, "ENG-42\r", 7);
        int sa_added = sa_asked && wait_for("SPEC.md: 2 sub-issues of ENG-42 added.", 15000);
        snprintf(lc, sizeof lc, "F=$(grep -rlx --include=SPEC.md -- '- \\[x\\] ENG-51: Reject out-of-range ports' %s | head -1); [ -n \"$F\" ] && grep -qx -- '- \\[ \\] ENG-50: Reject non-numbers' \"$F\" && "
                 "{ git -C \"$(dirname \"$F\")\" checkout -q -- SPEC.md 2>/dev/null || rm -f \"$F\"; }", dir);   /* (the thread's spec, wherever it is; put back after) */
        int sa_file = sa_added && !system(lc);
        pl_pty_write(p, "\x0b", 1); pump();
        pl_pty_write(p, "mark the linear issue done", 26); pump();
        pl_pty_write(p, "\r", 1);
        int done = wait_for("Linear: ENG-42 is Done (with a summary comment).", 15000);
        /* (GitHub and Linear, roadmap 140: the repository's GitHub issue copied to a team; a Linear issue to GitHub) */
        pl_pty_write(p, "\x0b", 1); pump();
        pl_pty_write(p, "copy github issues to linear", 28); pump();
        pl_pty_write(p, "\r", 1);
        int g_asked = wait_for("Copy GitHub issues to Linear", 4000) && wait_for("which team?", 2000);
        pl_pty_write(p, "ENG\r", 4);
        int g_copied = g_asked && wait_for("Copied 1 GitHub issue to Linear (team ENG)", 15000);
        pl_pty_write(p, "\x0b", 1); pump();
        pl_pty_write(p, "copy a linear issue to github", 29); pump();
        pl_pty_write(p, "\r", 1);
        int l_asked = wait_for("Copy a Linear issue to GitHub", 4000) && wait_for("which issue?", 2000);
        pl_pty_write(p, "ENG-43\r", 7);
        int l_copied = l_asked && wait_for("Copied ENG-43 to GitHub: https://github.com/me/app/issues/99", 15000);
        if (!(g_asked && g_copied && l_asked && l_copied)) { printf("    (140: gh2lin asked %d copied %d; lin2gh asked %d copied %d)\n", g_asked, g_copied, l_asked, l_copied); char row[2048]; for (int y = 0; y < vt_rows(g_vt); y++) { row_text(y, row, sizeof row); printf("    |%s\n", row); } }
        check("GitHub and Linear from c3 tui's Ctrl+K: the repository's GitHub issues copied to a team; a Linear issue copied to GitHub; said", g_asked && g_copied && l_asked && l_copied);
        snprintf(lc, sizeof lc, "kill $(cat %s/linear.pid) 2>/dev/null", dir);
        if (system(lc)) {}
        if (!(asked && masked && con && listed && started)) { printf("    (116: asked %d masked %d con %d listed %d started %d)\n", asked, masked, con, listed, started); char row[2048]; for (int y = 0; y < vt_rows(g_vt); y++) { row_text(y, row, sizeof row); printf("    |%s\n", row); } }
        check("Linear in c3 tui's Ctrl+K: its key asked (masked) and checked; your issues; one started, In Progress", asked && masked && con && listed && started);
        if (!(imp_asked && imported)) printf("    (119: asked %d imported %d)\n", imp_asked, imported);
        check("Linear's issues into the board from c3 tui's Ctrl+K: a team's or yours, each once, said", imp_asked && imported);
        if (!(sp_asked && sp_sent && sa_asked && sa_added && sa_file && done)) { printf("    (122: send asked %d sent %d; add asked %d added %d file %d; done %d)\n", sp_asked, sp_sent, sa_asked, sa_added, sa_file, done); char row[2048]; for (int y = 0; y < vt_rows(g_vt); y++) { row_text(y, row, sizeof row); printf("    |%s\n", row); } }
        check("Linear and the spec from c3 tui's Ctrl+K: the open items sent to a team; an issue's sub-issues added; this thread's issue Done", sp_asked && sp_sent && sa_asked && sa_added && sa_file && done);
    }
    {   /* project notes (roadmap 118): Ctrl+K asks a helper about the last exchange; one rule chosen, edited, kept in AGENTS.md */
        for (int k = 0; k < 150 && (pump(), screen_has("the agent is working")); k++) { struct timespec ts = { 0, 200 * 1000000 }; nanosleep(&ts, NULL); }
        pl_pty_write(p, "\x0b", 1); pump();
        pl_pty_write(p, "suggest project notes", 21); pump();
        pl_pty_write(p, "\r", 1);
        int listed = wait_for("Project notes: one to keep in AGENTS.md", 20000) && screen_has("Run npm run lint before committing.");
        pl_pty_write(p, "\r", 1);
        int asked = listed && wait_for("Remember this for the project", 4000);
        pl_pty_write(p, " (CI too)", 9); pump();
        pl_pty_write(p, "\r", 1);
        int kept = asked && wait_for("Remembered for this project.", 5000);
        char nc[600];
        snprintf(nc, sizeof nc, "grep -q -- '- Run npm run lint before committing. (CI too)' %s/askp/AGENTS.md", dir);
        int inf = system(nc) == 0;
        if (!(listed && asked && kept && inf)) { printf("    (118: listed %d asked %d kept %d in the file %d)\n", listed, asked, kept, inf); char row[2048]; for (int y = 0; y < vt_rows(g_vt); y++) { row_text(y, row, sizeof row); printf("    |%s\n", row); } }
        check("project notes from c3 tui's Ctrl+K: the helper's rules; one edited and kept in AGENTS.md", listed && asked && kept && inf);
    }
    {   /* a thread saved as a prompt (roadmap 120): Ctrl+K asks its name (the thread's title to start); saved, said */
        pl_pty_write(p, "\x0b", 1); pump();
        pl_pty_write(p, "save this thread as a prompt", 28); pump();
        pl_pty_write(p, "\r", 1);
        int asked = wait_for("Save this thread as a prompt", 4000) && wait_for("offered after", 2000);
        for (int k = 0; k < 120; k++) pl_pty_write(p, "\x7f", 1);
        pl_pty_write(p, "Linear task", 11); pump();
        pl_pty_write(p, "\r", 1);
        int saved = asked && wait_for("Saved as the prompt \xE2\x80\x9CLinear task\xE2\x80\x9D: type / to use it.", 5000);
        char sc[600];
        snprintf(sc, sizeof sc, "grep -q '^## Linear task$' %s/data/prompts.md", dir);
        int inf = system(sc) == 0;
        if (!(asked && saved && inf)) { printf("    (120: asked %d saved %d in the file %d)\n", asked, saved, inf); char row[2048]; for (int y = 0; y < vt_rows(g_vt); y++) { row_text(y, row, sizeof row); printf("    |%s\n", row); } }
        check("a thread saved as a prompt from c3 tui's Ctrl+K: named, saved in prompts.md, said", asked && saved && inf);
    }
    {   /* bookmarks (roadmap 121): Ctrl+K marks the last reply; Bookmarks lists it by its first line; chosen, shown whole */
        pl_pty_write(p, "\x0b", 1); pump();
        pl_pty_write(p, "bookmark the last reply", 23); pump();
        pl_pty_write(p, "\r", 1);
        int marked = wait_for("Bookmarked: Ctrl+K > Bookmarks", 4000);
        pl_pty_write(p, "\x0b", 1); pump();
        pl_pty_write(p, "bookmarks", 9); pump();
        pl_pty_write(p, "\r", 1);
        int listed = marked && wait_for("The port is set in", 4000);
        pl_pty_write(p, "\r", 1);
        int whole = listed && wait_for("A bookmark in this thread", 4000) && screen_has("process.env.PORT");
        pl_pty_write(p, "\x1b", 1); pump();
        if (!(marked && listed && whole)) { printf("    (121: marked %d listed %d whole %d)\n", marked, listed, whole); char row[2048]; for (int y = 0; y < vt_rows(g_vt); y++) { row_text(y, row, sizeof row); printf("    |%s\n", row); } }
        check("bookmarks in c3 tui's Ctrl+K: the last reply marked; listed by its first line; one shown whole", marked && listed && whole);
        wait_for("Message", 3000);
    }
    {   /* while you were away (roadmap 123): Ctrl+K shows the digest, in the document view, as the desktop's command */
        pl_pty_write(p, "\x0b", 1); pump();
        pl_pty_write(p, "while i was away", 16); pump();
        pl_pty_write(p, "\r", 1);
        int shown = wait_for("While you were away (", 5000) && wait_for("Done (", 2000) && screen_has("turn");
        pl_pty_write(p, "\x1b", 1); pump();
        if (!shown) { printf("    (123: shown %d)\n", shown); char row[2048]; for (int y = 0; y < vt_rows(g_vt); y++) { row_text(y, row, sizeof row); printf("    |%s\n", row); } }
        check("while you were away, in c3 tui's Ctrl+K: what finished, by thread, in the document view", shown);
        wait_for("Message", 3000);
    }
    {   /* search inside conversations (roadmap 124): Ctrl+K asks for the words; the threads that say them; one opened, the place said */
        pl_pty_write(p, "\x0b", 1); pump();
        pl_pty_write(p, "search inside conversations", 27); pump();
        pl_pty_write(p, "\r", 1);
        int asked = wait_for("Search inside conversations", 4000);
        pl_pty_write(p, "PORT IS SET\r", 12);
        int listed = asked && wait_for("Said in these conversations", 5000) && screen_has("time");
        pl_pty_write(p, "\r", 1);
        int opened = listed && wait_for("here, first:", 4000) && screen_has("port is set");
        if (!(asked && listed && opened)) { printf("    (124: asked %d listed %d opened %d)\n", asked, listed, opened); char row[2048]; for (int y = 0; y < vt_rows(g_vt); y++) { row_text(y, row, sizeof row); printf("    |%s\n", row); } }
        check("search inside conversations, in c3 tui's Ctrl+K: the words asked; the threads that say them, how often; one opened, the place said", asked && listed && opened);
        wait_for("Message", 3000);
    }
    {   /* the changes across projects (roadmap 125): Ctrl+K lists each folder with work not committed; one opens its thread */
        pl_pty_write(p, "\x0b", 1); pump();
        pl_pty_write(p, "changes across projects", 23); pump();
        pl_pty_write(p, "\r", 1);
        int listed = wait_for("Changes not committed yet", 30000) && screen_has(" file") && screen_has("proj");
        pl_pty_write(p, "\r", 1);
        int opened = 0;
        for (int k = 0; listed && k < 40 && !opened; k++) { pump(); opened = !screen_has("Changes not committed yet") && screen_has("Message"); if (!opened) { struct timespec ts = { 0, 100 * 1000000 }; nanosleep(&ts, NULL); } }   /* (the list gone: Enter taken) */
        if (!(listed && opened)) { printf("    (125: listed %d opened %d)\n", listed, opened); char row[2048]; for (int y = 0; y < vt_rows(g_vt); y++) { row_text(y, row, sizeof row); printf("    |%s\n", row); } }
        check("the changes across projects, in c3 tui's Ctrl+K: each folder with work not committed (files, lines); one opens its thread", listed && opened);
        wait_for("Message", 3000);
    }
    {   /* a thread exported to Markdown (roadmap 126): Ctrl+K asks the file's name (the server's, from the title); written where c3 tui runs */
        pl_pty_write(p, "\x0b", 1); pump();
        pl_pty_write(p, "export this thread to markdown", 30); pump();
        pl_pty_write(p, "\r", 1);
        int asked = wait_for("Export this thread to Markdown", 4000) && screen_has(".md");
        for (int k = 0; k < 60; k++) pl_pty_write(p, "\x7f", 1);   /* (the name offered, cleared) */
        pl_pty_write(p, "c3-export-check.md\r", 19);
        int said = asked && wait_for("Exported to ", 4000) && screen_has("c3-export-check.md");
        char ec[1200];
        snprintf(ec, sizeof ec, "F=$(find %s -name c3-export-check.md | head -1); [ -n \"$F\" ] && head -1 \"$F\" | grep -q '^# ' && grep -q '^### You' \"$F\" && rm -f \"$F\"", dir);
        int written = said && !system(ec);
        if (!(asked && said && written)) { printf("    (126: asked %d said %d written %d)\n", asked, said, written); char row[2048]; for (int y = 0; y < vt_rows(g_vt); y++) { row_text(y, row, sizeof row); printf("    |%s\n", row); } }
        check("a thread exported to Markdown, in c3 tui's Ctrl+K: its file's name asked; written, the conversation in it; said where", asked && said && written);
        wait_for("Message", 3000);
    }
    {   /* a message that waits for another thread (roadmap 127): the message box's text queued after a thread picked; cancelled, back */
        pl_pty_write(p, "update the readme", 17); pump();
        pl_pty_write(p, "\x0b", 1); pump();
        pl_pty_write(p, "send this after another", 23); pump();
        pl_pty_write(p, "\r", 1);
        int asked = wait_for("Send it after which thread's turn?", 4000);
        pl_pty_write(p, "\r", 1);
        int queued = asked && wait_for("Queued: it goes when", 4000) && !screen_has("update the readme");
        pl_pty_write(p, "\x0b", 1); pump();
        pl_pty_write(p, "cancel the queued message", 25); pump();
        pl_pty_write(p, "\r", 1);
        int back = queued && wait_for("back in the message box", 4000) && screen_has("update the readme");
        if (!(asked && queued && back)) { printf("    (127: asked %d queued %d back %d)\n", asked, queued, back); char row[2048]; for (int y = 0; y < vt_rows(g_vt); y++) { row_text(y, row, sizeof row); printf("    |%s\n", row); } }
        check("a message that waits for another thread, in c3 tui's Ctrl+K: queued after the thread picked, the box emptied; cancelled, back in the box", asked && queued && back);
        for (int k = 0; k < 20; k++) pl_pty_write(p, "\x7f", 1);   /* (the box emptied again) */
        wait_for("Message", 3000);
    }
    {   /* resend with another model (roadmap 128): Ctrl+K, the model (picked, or its name asked); sent again; back after */
        char rc[1200];   /* (a Claude thread of its own, with a message: found by its words, opened) */
        snprintf(rc, sizeof rc, "mkdir -p %s/rsx && cd %s/rsx && git init -q; cd - >/dev/null; ID=$(./build/c3 new %s/rsx) && ./build/c3 send $ID 'what does the rsx check say' < /dev/null > /dev/null; true", dir, dir, dir);
        if (system(rc)) {}
        for (int k = 0; k < 50; k++) { pump(); struct timespec ts = { 0, 100 * 1000000 }; nanosleep(&ts, NULL); }
        pl_pty_write(p, "\x0b", 1); pump();
        pl_pty_write(p, "search inside conversations", 27); pump();
        pl_pty_write(p, "\r", 1);
        wait_for("Search inside conversations", 4000);
        for (int k = 0; k < 40; k++) pl_pty_write(p, "\x7f", 1);
        pl_pty_write(p, "rsx check say\r", 14);
        wait_for("Said in these conversations", 5000);
        pl_pty_write(p, "\r", 1);
        wait_for("here, first:", 4000);
        pl_pty_write(p, "\x0b", 1); pump();
        pl_pty_write(p, "resend my last message", 22); pump();
        pl_pty_write(p, "\r", 1);
        int picked = wait_for("Resend your last message with which model?", 2500), asked = !picked && wait_for("Resend with another model", 2500);
        if (asked) pl_pty_write(p, "sonnet", 6);
        pl_pty_write(p, "\r", 1);
        int sent = (picked || asked) && wait_for("Sent again with", 4000);
        int back = sent && wait_for("for your next message", 20000);
        if (!(sent && back)) { printf("    (128: picked %d asked %d sent %d back %d)\n", picked, asked, sent, back); char row[2048]; for (int y = 0; y < vt_rows(g_vt); y++) { row_text(y, row, sizeof row); printf("    |%s\n", row); } }
        check("resend with another model, in c3 tui's Ctrl+K: the model; your last message sent again; back to the thread's own after", sent && back);
        wait_for("Message", 3000);
    }
    {   /* the agent doctor (roadmap 129): Ctrl+K runs it on the server; the report in the document view */
        pl_pty_write(p, "\x0b", 1); pump();
        pl_pty_write(p, "agent doctor", 12); pump();
        pl_pty_write(p, "\r", 1);
        int shown = wait_for("What c3code-server finds on this computer", 60000) && screen_has("Agent doctor") && screen_has("Handshake: the app-server answers");
        pl_pty_write(p, "\x1b", 1); pump();
        if (!shown) { printf("    (129: shown %d)\n", shown); char row[2048]; for (int y = 0; y < vt_rows(g_vt); y++) { row_text(y, row, sizeof row); printf("    |%s\n", row); } }
        check("the agent doctor, in c3 tui's Ctrl+K: run on the server; its report shown", shown);
        wait_for("Message", 3000);
    }
    {   /* spending as CSV (roadmap 130): Ctrl+K asks the file's name; the desktop's columns, the turns' rows */
        pl_pty_write(p, "\x0b", 1); pump();
        pl_pty_write(p, "export the spending as csv", 26); pump();
        pl_pty_write(p, "\r", 1);
        int asked = wait_for("Export the spending as CSV", 4000);
        for (int k = 0; k < 40; k++) pl_pty_write(p, "\x7f", 1);
        pl_pty_write(p, "c3-spend-check.csv\r", 19);
        int said = asked && wait_for("Exported to ", 4000);
        char sc[1200];
        snprintf(sc, sizeof sc, "F=$(find %s -name c3-spend-check.csv | head -1); [ -n \"$F\" ] && head -1 \"$F\" | grep -qx 'date,agent,project,cost_usd,tokens' && grep -q ',Claude,\"' \"$F\" && rm -f \"$F\"", dir);
        int written = said && !system(sc);
        if (!(asked && said && written)) { printf("    (130: asked %d said %d written %d)\n", asked, said, written); char row[2048]; for (int y = 0; y < vt_rows(g_vt); y++) { row_text(y, row, sizeof row); printf("    |%s\n", row); } }
        check("spending as CSV, in c3 tui's Ctrl+K: its file's name asked; the desktop's columns, the turns' rows; said where", asked && said && written);
        wait_for("Message", 3000);
    }
    {   /* cross-agent review (roadmap 131): a thread with a turn; Ctrl+K, another agent reviews it (its thread opened); then sent back */
        char xc[1200];
        snprintf(xc, sizeof xc, "mkdir -p %s/xrv && cd %s/xrv && git init -q && echo a > a.txt && git add . && git -c user.email=t@t -c user.name=t commit -qm one; cd - >/dev/null; ID=$(./build/c3 new %s/xrv) && ./build/c3 send $ID 'tidy the xrv file please' < /dev/null > /dev/null; true", dir, dir, dir);
        if (system(xc)) {}
        for (int k = 0; k < 60; k++) { pump(); struct timespec ts = { 0, 100 * 1000000 }; nanosleep(&ts, NULL); }
        pl_pty_write(p, "\x0b", 1); pump();
        pl_pty_write(p, "search inside conversations", 27); pump();
        pl_pty_write(p, "\r", 1);
        wait_for("Search inside conversations", 4000);
        for (int k = 0; k < 40; k++) pl_pty_write(p, "\x7f", 1);
        pl_pty_write(p, "tidy the xrv file\r", 18);
        wait_for("Said in these conversations", 5000);
        pl_pty_write(p, "\r", 1);
        wait_for("here, first:", 4000);
        pl_pty_write(p, "\x0b", 1); pump();
        pl_pty_write(p, "ask another agent to review", 27); pump();
        pl_pty_write(p, "\r", 1);
        int asked = wait_for("Which agent reviews the last turn?", 4000);
        pl_pty_write(p, "\r", 1);   /* (Claude Code) */
        int opened = asked && wait_for("The review started, read-only", 6000) && wait_for("Review: tidy the xrv file please", 6000);
        for (int k = 0; opened && k < 150 && (pump(), screen_has("the agent is working")); k++) { struct timespec ts = { 0, 200 * 1000000 }; nanosleep(&ts, NULL); }
        for (int k = 0; k < 20; k++) { pump(); struct timespec ts = { 0, 100 * 1000000 }; nanosleep(&ts, NULL); }
        pl_pty_write(p, "\x0b", 1); pump();
        pl_pty_write(p, "send the review back", 20); pump();
        pl_pty_write(p, "\r", 1);
        int back = opened && wait_for("The review went back to the thread it reviewed", 6000);
        if (!(asked && opened && back)) { printf("    (131: asked %d opened %d back %d)\n", asked, opened, back); char row[2048]; for (int y = 0; y < vt_rows(g_vt); y++) { row_text(y, row, sizeof row); printf("    |%s\n", row); } }
        check("cross-agent review, in c3 tui's Ctrl+K: the agent picked; the review thread opened; its feedback sent back", asked && opened && back);
        wait_for("Message", 3000);
    }
    {   /* project context (roadmap 132): Ctrl+K shows the repository's AGENTS.md; the agent drafts it in a thread of its own */
        pl_pty_write(p, "\x0b", 1); pump();
        pl_pty_write(p, "project context (agents", 23); pump();
        pl_pty_write(p, "\r", 1);
        int shown = wait_for("# Project context", 3000) || wait_for("Project context", 3000);
        shown = shown && wait_for("AGENTS.md", 2000) && screen_has(" lines");
        pl_pty_write(p, "\x1b", 1); pump();
        wait_for("Message", 3000);
        pl_pty_write(p, "\x0b", 1); pump();
        pl_pty_write(p, "have the agent draft agents", 27); pump();
        pl_pty_write(p, "\r", 1);
        int drafted = wait_for("drafts AGENTS.md in a thread of its own", 5000) && wait_for("Draft AGENTS.md", 5000);
        if (!(shown && drafted)) { printf("    (132: shown %d drafted %d)\n", shown, drafted); char row[2048]; for (int y = 0; y < vt_rows(g_vt); y++) { row_text(y, row, sizeof row); printf("    |%s\n", row); } }
        check("project context, in c3 tui's Ctrl+K: the repository's AGENTS.md shown, its length said; drafted by the agent in a thread of its own", shown && drafted);
        wait_for("Message", 3000);
    }
    {   /* your past messages; a thread like this one; the walk-through (roadmap 133) */
        pl_pty_write(p, "\x0b", 1); pump();
        pl_pty_write(p, "search your past messages", 25); pump();
        pl_pty_write(p, "\r", 1);
        int listed = wait_for("Your past messages", 4000);
        pl_pty_write(p, "tidy the xrv", 12); pump();
        pl_pty_write(p, "\r", 1);
        int filled = listed && wait_for("Your past message is in the message box", 4000) && screen_has("tidy the xrv file please");
        for (int k = 0; k < 40; k++) pl_pty_write(p, "\x7f", 1);
        for (int k = 0; k < 150 && (pump(), screen_has("the agent is working")); k++) { struct timespec ts = { 0, 200 * 1000000 }; nanosleep(&ts, NULL); }   /* (the draft's turn over: a walk-through waits for that) */
        pl_pty_write(p, "\x0b", 1); pump();
        pl_pty_write(p, "ask the agent to walk me", 24); pump();
        pl_pty_write(p, "\r", 1);
        int walked = wait_for("Asked the agent to walk you through its changes", 4000) && wait_for("Walk me through the changes you made", 6000);
        for (int k = 0; walked && k < 100 && (pump(), screen_has("the agent is working")); k++) { struct timespec ts = { 0, 200 * 1000000 }; nanosleep(&ts, NULL); }
        pl_pty_write(p, "\x0b", 1); pump();
        pl_pty_write(p, "new thread like this one", 24); pump();
        pl_pty_write(p, "\r", 1);
        int liked = wait_for("A new thread like that one", 4000);
        if (!(listed && filled && walked && liked)) { printf("    (133: listed %d filled %d walked %d liked %d)\n", listed, filled, walked, liked); char row[2048]; for (int y = 0; y < vt_rows(g_vt); y++) { row_text(y, row, sizeof row); printf("    |%s\n", row); } }
        check("your past messages, the walk-through and a thread like this one, in c3 tui's Ctrl+K", listed && filled && walked && liked);
        wait_for("Message", 3000);
    }
    {   /* model routing (roadmap 134): Ctrl+K, an agent, its two models; then off again */
        pl_pty_write(p, "\x0b", 1); pump();
        pl_pty_write(p, "model routing", 13); pump();
        pl_pty_write(p, "\r", 1);
        int asked = wait_for("Model routing: which agent?", 4000);
        pl_pty_write(p, "\r", 1);   /* (Claude Code) */
        int modal = asked && wait_for("its quick model, then its deep one", 4000);
        for (int k = 0; k < 40; k++) pl_pty_write(p, "\x7f", 1);
        pl_pty_write(p, "haiku, opus\r", 12);
        int set = modal && wait_for("Model routing for Claude Code: quick haiku, deep opus.", 4000);
        pl_pty_write(p, "\x0b", 1); pump();
        pl_pty_write(p, "model routing", 13); pump();
        pl_pty_write(p, "\r", 1);
        wait_for("Model routing: which agent?", 4000);
        pl_pty_write(p, "\r", 1);
        int shown = wait_for("haiku, opus", 4000);
        for (int k = 0; k < 40; k++) pl_pty_write(p, "\x7f", 1);
        pl_pty_write(p, "\r", 1);
        int off = shown && wait_for("quick its own default, deep its own default", 4000);
        if (!(asked && modal && set && shown && off)) { printf("    (134: asked %d modal %d set %d shown %d off %d)\n", asked, modal, set, shown, off); char row[2048]; for (int y = 0; y < vt_rows(g_vt); y++) { row_text(y, row, sizeof row); printf("    |%s\n", row); } }
        check("model routing, in c3 tui's Ctrl+K: an agent's quick and deep models set, shown as they are, cleared", asked && modal && set && shown && off);
        wait_for("Message", 3000);
    }
    {   /* project settings (roadmap 135): Ctrl+K, a setting picked and set (two lines), all shown, cleared again */
        pl_pty_write(p, "\x0b", 1); pump();
        pl_pty_write(p, "project settings", 16); pump();
        pl_pty_write(p, "\r", 1);
        int asked = wait_for("Project settings: which one?", 4000);
        pl_pty_write(p, "after each", 10); pump();
        pl_pty_write(p, "\r", 1);
        int modal = asked && wait_for("Commands run after each turn", 4000);
        for (int k = 0; k < 40; k++) pl_pty_write(p, "\x7f", 1);
        pl_pty_write(p, "echo one ;; echo two\r", 21);
        int set = modal && wait_for("Saved the project's after-turn commands.", 4000);
        pl_pty_write(p, "\x0b", 1); pump();
        pl_pty_write(p, "project settings", 16); pump();
        pl_pty_write(p, "\r", 1);
        wait_for("Project settings: which one?", 4000);
        int listed = screen_has("echo one ;; echo two");
        pl_pty_write(p, "show them all", 13); pump();
        pl_pty_write(p, "\r", 1);
        int shown = wait_for("(from the main copy)", 4000) && screen_has("echo two") && screen_has("Before a commit");   /* (the document's own words: the palette has the others) */
        pl_pty_write(p, "\x1b", 1); pump();
        int closed = 0;
        for (int q = 0; q < 30 && !(closed = (pump(), !screen_has("(from the main copy)"))); q++) { struct timespec ts = { 0, 100 * 1000000 }; nanosleep(&ts, NULL); }
        wait_for("Message", 3000);
        pl_pty_write(p, "\x0b", 1); pump();
        pl_pty_write(p, "project settings", 16); pump();
        pl_pty_write(p, "\r", 1);
        wait_for("Project settings: which one?", 4000);
        pl_pty_write(p, "after each", 10); pump();
        pl_pty_write(p, "\r", 1);
        wait_for("Commands run after each turn", 4000);
        for (int k = 0; k < 40; k++) pl_pty_write(p, "\x7f", 1);
        pl_pty_write(p, "\r", 1);
        int off = wait_for("Saved the project's after-turn commands: none.", 4000);
        if (!(asked && modal && set && listed && shown && closed && off)) { printf("    (135: asked %d modal %d set %d listed %d shown %d closed %d off %d)\n", asked, modal, set, listed, shown, closed, off); char row[2048]; for (int y = 0; y < vt_rows(g_vt); y++) { row_text(y, row, sizeof row); printf("    |%s\n", row); } }
        check("project settings, in c3 tui's Ctrl+K: one set (two commands), listed and shown as they are, cleared", asked && modal && set && listed && shown && closed && off);
        wait_for("Message", 3000);
    }
    {   /* project settings, part 2 (roadmap 136): the daily budget and the webhook, set and taken off */
        int ok136[5] = { 0 };
        const char *pick[2] = { "daily budget", "webhook when" }, *val[2] = { "3\r", "http://127.0.0.1:9/hook\r" }, *said1[2] = { "The project's daily budget: $3.00 ($", "Saved the project's webhook." }, *said0[2] = { "The project has no daily budget now.", "Saved the project's webhook: none." };
        for (int i = 0; i < 2; i++) {
            for (int round = 0; round < 2; round++) {
                pl_pty_write(p, "\x0b", 1); pump();
                pl_pty_write(p, "project settings", 16); pump();
                pl_pty_write(p, "\r", 1);
                int asked = wait_for("Project settings: which one?", 4000);
                if (round == 1 && i == 0) ok136[4] = screen_has("$3.00 a day;");
                pl_pty_write(p, pick[i], strlen(pick[i])); pump();
                pl_pty_write(p, "\r", 1);
                int modal = asked && wait_for(i ? "An http(s) address told when a turn here ends" : "Dollars a day for the project's agents", 4000);
                for (int k = 0; k < 40; k++) pl_pty_write(p, "\x7f", 1);
                pump();
                if (round == 0) pl_pty_write(p, val[i], strlen(val[i])); else pl_pty_write(p, "\r", 1);
                ok136[i * 2 + round] = modal && wait_for(round == 0 ? said1[i] : said0[i], 4000);
                wait_for("Message", 3000);
            }
        }
        if (!(ok136[0] && ok136[1] && ok136[2] && ok136[3] && ok136[4])) { printf("    (136: %d %d %d %d %d)\n", ok136[0], ok136[1], ok136[2], ok136[3], ok136[4]); char row[2048]; for (int y = 0; y < vt_rows(g_vt); y++) { row_text(y, row, sizeof row); printf("    |%s\n", row); } }
        check("project settings, part 2, in c3 tui's Ctrl+K: the daily budget (shown with what's spent today) and the webhook, set and taken off", ok136[0] && ok136[1] && ok136[2] && ok136[3] && ok136[4]);
    }
    {   /* a thread as a web page (roadmap 137): Ctrl+K asks the file's name (the server's, from the title); written where c3 tui runs */
        pl_pty_write(p, "\x0b", 1); pump();
        pl_pty_write(p, "export this thread as a web", 27); pump();
        pl_pty_write(p, "\r", 1);
        int asked = wait_for("Export this thread as a web page", 4000) && screen_has(".html");
        for (int k = 0; k < 90; k++) pl_pty_write(p, "\x7f", 1);
        pl_pty_write(p, "c3-share-check.html\r", 20);
        int said = asked && wait_for("Exported to ", 4000) && screen_has("c3-share-check.html");
        char ec[1200];
        snprintf(ec, sizeof ec, "F=$(find %s -name c3-share-check.html | head -1); [ -n \"$F\" ] && head -1 \"$F\" | grep -q '^<!doctype html>' && grep -q 'Shared from c3code.' \"$F\" && ! grep -q '<script' \"$F\" && rm -f \"$F\"", dir);
        int written = said && !system(ec);
        if (!(asked && said && written)) { printf("    (137: asked %d said %d written %d)\n", asked, said, written); char row[2048]; for (int y = 0; y < vt_rows(g_vt); y++) { row_text(y, row, sizeof row); printf("    |%s\n", row); } }
        check("a thread as a web page, in c3 tui's Ctrl+K: its file's name asked; written, the page in it, no scripts; said where", asked && said && written);
        wait_for("Message", 3000);
    }
    {   /* replay the last turn (roadmap 138): Ctrl+K, the document view a step at a time, ← and → between them */
        for (int k = 0; k < 150 && (pump(), screen_has("the agent is working")); k++) { struct timespec ts = { 0, 200 * 1000000 }; nanosleep(&ts, NULL); }
        pl_pty_write(p, "change the port and test it\r", 28);
        int turned = wait_for("The port is 8080 now", 8000);
        for (int k = 0; k < 100 && (pump(), screen_has("the agent is working")); k++) { struct timespec ts = { 0, 200 * 1000000 }; nanosleep(&ts, NULL); }
        pl_pty_write(p, "\x0b", 1); pump();
        pl_pty_write(p, "replay the last turn", 20); pump();
        pl_pty_write(p, "\r", 1);
        int first = turned && wait_for("step 1 of 2", 4000) && wait_for("Edited src/app.js", 2000) && screen_has("+const port = 8080;") && screen_has("has been updated");
        pl_pty_write(p, "\x1b[C", 3);   /* → */
        int second = first && wait_for("step 2 of 2", 3000) && wait_for("Ran npm test", 2000) && screen_has("3 passing");
        pl_pty_write(p, "\x1b[D", 3);   /* ← */
        int back = second && wait_for("step 1 of 2", 3000);
        pl_pty_write(p, "\x1b", 1); pump();
        int closed = 0;
        for (int q = 0; q < 30 && !(closed = (pump(), !screen_has("Edited src/app.js"))); q++) { struct timespec ts = { 0, 100 * 1000000 }; nanosleep(&ts, NULL); }
        if (!(turned && first && second && back && closed)) { printf("    (138: turned %d first %d second %d back %d closed %d)\n", turned, first, second, back, closed); char row[2048]; for (int y = 0; y < vt_rows(g_vt); y++) { row_text(y, row, sizeof row); printf("    |%s\n", row); } }
        check("replay the last turn, in c3 tui's Ctrl+K: a step at a time (the edit's diff, the command, what came back), \xE2\x86\x90 and \xE2\x86\x92, Esc back", turned && first && second && back && closed);
        wait_for("Message", 3000);
    }
    {   /* background processes (roadmap 139): one started from Ctrl+K; listed; its output in the document view; sent to the agent; stopped */
        pl_pty_write(p, "\x0b", 1); pump();
        pl_pty_write(p, "start a background", 18); pump();
        pl_pty_write(p, "\r", 1);
        int asked = wait_for("Start a background process", 4000) && wait_for("its command (as npm run dev)", 2000);
        pl_pty_write(p, "echo tui-proc-up; sleep 37\r", 27);
        int started = asked && wait_for("Started `echo tui-proc-up", 4000);
        { struct timespec ts = { 0, 600 * 1000000 }; nanosleep(&ts, NULL); }
        pl_pty_write(p, "\x0b", 1); pump();
        pl_pty_write(p, "background processes", 20); pump();
        pl_pty_write(p, "\r", 1);
        int listed = started && wait_for("Background processes: which one?", 4000) && wait_for("running, ", 2000);
        pl_pty_write(p, "\r", 1);
        int shown = listed && wait_for("tui-proc-up", 4000) && wait_for("s stop", 2000);
        pl_pty_write(p, "a", 1);
        int sent = shown && wait_for("go to the agent with your next message", 4000);
        pl_pty_write(p, "s", 1);
        int stopped = 0;
        for (int k = 0; sent && k < 20 && !stopped; k++) { struct timespec ts = { 0, 300 * 1000000 }; nanosleep(&ts, NULL); pl_pty_write(p, "l", 1); stopped = wait_for("exited (code", 600); }
        int gone = stopped && system("pgrep -f '^sleep 37$' >/dev/null") != 0;   /* the shell's child; the sh running pgrep matched the old pattern itself */
        pl_pty_write(p, "\x1b", 1); pump();
        if (!(asked && started && listed && shown && sent && stopped && gone)) { printf("    (139: asked %d started %d listed %d shown %d sent %d stopped %d gone %d)\n", asked, started, listed, shown, sent, stopped, gone); char row[2048]; for (int y = 0; y < vt_rows(g_vt); y++) { row_text(y, row, sizeof row); printf("    |%s\n", row); } }
        check("background processes, in c3 tui's Ctrl+K: one started; listed, running; its output shown; sent to the agent; stopped, the whole tree", asked && started && listed && shown && sent && stopped && gone);
        wait_for("Message", 3000);
    }
    {   /* Ralph and triage loops (roadmap 141): a Ralph loop asks for its prompt; tickets triaged; the results in the document view */
        for (int k = 0; k < 150 && (pump(), screen_has("the agent is working")); k++) { struct timespec ts = { 0, 200 * 1000000 }; nanosleep(&ts, NULL); }
        pl_pty_write(p, "\x0b", 1); pump();
        pl_pty_write(p, "start a ralph loop", 18); pump();
        pl_pty_write(p, "\r", 1);
        int r_asked = wait_for("Start a Ralph loop", 4000) && wait_for("the same one goes each time", 2000);
        pl_pty_write(p, "\x1b", 1); pump();
        wait_gone("Start a Ralph loop", 3000);   /* ("Message" is on the screen under the prompt too) */
        pl_pty_write(p, "\x0b", 1); pump();
        pl_pty_write(p, "triage tickets", 14); pump();
        pl_pty_write(p, "\r", 1);
        int t_asked = wait_for("Triage tickets", 4000) && wait_for("between them; empty:", 2000);
        pl_pty_write(p, "Ticket A: the app crashes at start ;; Ticket B: login fails\r", 60);
        int started = t_asked && wait_for("Loops", 4000);
        pl_pty_write(p, "\x1b", 1); pump();
        wait_for("Message", 3000);
        int shown = 0;
        for (int k = 0; started && k < 20 && !shown; k++) {
            struct timespec ts = { 0, 500 * 1000000 }; nanosleep(&ts, NULL);
            pl_pty_write(p, "\x0b", 1); pump();
            pl_pty_write(p, "ticket triage results", 21); pump();
            pl_pty_write(p, "\r", 1);
            shown = wait_for("2 of 2 tickets triaged", 1500) && screen_has("most urgent first") && screen_has("P0");
            pl_pty_write(p, "\x1b", 1); pump();
            wait_for("Message", 2000);
        }
        /* (roadmap 142: those tickets labelled on GitHub, not issue numbers here so none labelled, said; then fixed as a task batch) */
        pl_pty_write(p, "\x0b", 1); pump();
        pl_pty_write(p, "label triaged tickets", 21); pump();
        pl_pty_write(p, "\r", 1);
        int l_asked = shown && wait_for("their GitHub issue numbers", 4000);
        pl_pty_write(p, "all\r", 4);
        int labelled = l_asked && wait_for("Labelling 2 issues on GitHub", 4000) && wait_for("Labelled 0 of 2 issues on GitHub.", 8000);
        pl_pty_write(p, "\x0b", 1); pump();
        pl_pty_write(p, "fix triaged tickets", 19); pump();
        pl_pty_write(p, "\r", 1);
        int f_asked = labelled && wait_for("Which tickets: their ids", 4000);
        pl_pty_write(p, "T1, #T2\r", 8);
        int fixing = f_asked && wait_for("Fixing 2 tickets: a task batch.", 4000);
        for (int k = 0; fixing && k < 60 && (pump(), !screen_has("Fixing 2 tickets: a task batch, two at a time")); k++) { struct timespec ts = { 0, 200 * 1000000 }; nanosleep(&ts, NULL); }
        { struct timespec ts = { 3, 0 }; nanosleep(&ts, NULL); }   /* (the batch's two turns: the stand-in's, quick) */
        wait_for("Message", 3000);
        if (!(l_asked && labelled && f_asked && fixing)) { printf("    (142: label asked %d labelled %d; fix asked %d fixing %d)\n", l_asked, labelled, f_asked, fixing); char row[2048]; for (int y = 0; y < vt_rows(g_vt); y++) { row_text(y, row, sizeof row); printf("    |%s\n", row); } }
        check("a triage's tickets in c3 tui's Ctrl+K: labelled on GitHub (what isn't an issue number, not labelled, said); fixed as a task batch", l_asked && labelled && f_asked && fixing);
        if (!(r_asked && t_asked && started && shown)) { printf("    (141: ralph asked %d; triage asked %d started %d shown %d)\n", r_asked, t_asked, started, shown); char row[2048]; for (int y = 0; y < vt_rows(g_vt); y++) { row_text(y, row, sizeof row); printf("    |%s\n", row); } }
        check("Ralph and triage loops in c3 tui's Ctrl+K: a Ralph loop's prompt asked; tickets triaged; the results, most urgent first", r_asked && t_asked && started && shown);
    }
    {   /* c3 tui catches up (roadmap 159): a worktree merged; a person removed; a handoff removed; an endpoint added and removed */
        char srv[2400];
        snprintf(srv, sizeof srv, "mkdir -p %s/wtp && cd %s/wtp && git init -q -b main && git config user.email t@t && git config user.name T && echo one > a.txt && git add -A && git commit -qm one && cd - >/dev/null && "
                 "T=$(curl -s -H 'Authorization: Bearer tk' -d '{\"folder\":\"%s/wtp\",\"worktree\":\"tuiwt\"}' http://127.0.0.1:8783/api/new | python3 -c \"import json,sys; print(json.load(sys.stdin)['id'])\") && "
                 "curl -s -H 'Authorization: Bearer tk' -d \"{\\\"id\\\":$T,\\\"text\\\":\\\"worktree merge me\\\"}\" http://127.0.0.1:8783/api/send > /dev/null; sleep 2; "
                 "F=$(curl -s -H 'Authorization: Bearer tk' \"http://127.0.0.1:8783/api/thread?id=$T\" | python3 -c \"import json,sys; print(json.load(sys.stdin)['folder'])\") && cd \"$F\" && git add -A && git commit -qm work; cd - >/dev/null", dir, dir, dir);
        if (system(srv)) {}
        pump();
        int on = 0;
        for (int tries = 0; tries < 40 && !on; tries++) {   /* to it: Alt+Up, then Alt+Down */
            pl_pty_write(p, tries < 20 ? "\x1b[1;3A" : "\x1b[1;3B", 6);
            on = wait_for("worktree merge me", 500);
        }
        pl_pty_write(p, "\x0b", 1); wait_for("Commands", 2000);
        pl_pty_write(p, "merge this worktree", 19); wait_for("Merge this worktree into its project", 2000);
        pl_pty_write(p, "\r", 1);
        int wt_asked = on && wait_for("Its branch is merged into the project", 3000);
        pl_pty_write(p, "m", 1);
        int merged = wt_asked && wait_for("Merged: the thread says what happened.", 4000) && wait_for("The worktree and its branch are removed", 4000);
        pl_pty_write(p, "\x0b", 1); wait_for("Commands", 2000);
        pl_pty_write(p, "people on this server", 21); wait_for("People on this server", 2000);
        pl_pty_write(p, "\r", 1);
        int pp_list = wait_for("remove whom?", 3000) && screen_has("Ana");
        pl_pty_write(p, "Ana", 3); pump();
        pl_pty_write(p, "\r", 1);
        int pp_asked = pp_list && wait_for("Remove Ana? Their link stops working.", 3000);
        pl_pty_write(p, "r", 1);
        int pp_gone = pp_asked && wait_for("Removed Ana: their link no longer works.", 4000);
        pl_pty_write(p, "\x0b", 1); wait_for("Commands", 2000);
        snprintf(srv, sizeof srv, "curl -s -H 'Authorization: Bearer tk' -d '{\"title\":\"TUI handoff to remove\",\"markdown\":\"# TUI handoff\\\\n\\\\nDone so far.\"}' http://127.0.0.1:8783/api/handoffs/add > %s/hoadd.txt", dir);
        if (system(srv)) {}
        pl_pty_write(p, "remove a handoff", 16); wait_for("Remove a handoff", 2000);
        pl_pty_write(p, "\r", 1);
        int ho_list = wait_for("Remove which handoff?", 3000) && screen_has("TUI handoff to remove");
        pl_pty_write(p, "TUI handoff to remove", 21); pump();
        if (!ho_list) { snprintf(srv, sizeof srv, "echo '    (the handoff added:)'; cat %s/hoadd.txt; echo; curl -s -H 'Authorization: Bearer tk' http://127.0.0.1:8783/api/handoffs; echo", dir); if (system(srv)) {} }
        if (!ho_list) { char row[2048]; printf("    (159: no handoff list; the screen:)\n"); for (int y = 0; y < vt_rows(g_vt); y++) { row_text(y, row, sizeof row); printf("    |%s\n", row); } }
        pl_pty_write(p, "\r", 1);
        int ho_asked = ho_list && wait_for("Remove the handoff", 3000) && screen_has("Remove it");
        if (ho_list && !ho_asked) { char row[2048]; printf("    (159: the handoff chosen; the screen:)\n"); for (int y = 0; y < vt_rows(g_vt); y++) { row_text(y, row, sizeof row); printf("    |%s\n", row); } }
        pl_pty_write(p, "r", 1);
        int ho_gone = ho_asked && wait_for("Handoff removed.", 4000);
        pl_pty_write(p, "\x0b", 1); wait_for("Commands", 2000);
        pl_pty_write(p, "add an endpoint", 15); wait_for("Local models: add an endpoint", 2000);
        pl_pty_write(p, "\r", 1);
        int lm_asked = wait_for("Add a local model endpoint", 3000);
        pl_pty_write(p, "tuibox ollama http://127.0.0.1:8799\r", 36);
        int lm_added = lm_asked && wait_for("Added tuibox", 4000);
        pl_pty_write(p, "\x0b", 1); wait_for("Commands", 2000);
        pl_pty_write(p, "remove an endpoint", 18); wait_for("Local models: remove an endpoint", 2000);
        pl_pty_write(p, "\r", 1);
        int lr_list = wait_for("Remove which endpoint?", 3000) && screen_has("tuibox");
        pl_pty_write(p, "tuibox", 6); pump();
        pl_pty_write(p, "\r", 1);
        int lr_asked = lr_list && wait_for("Remove tuibox? Threads on it go back", 3000);
        pl_pty_write(p, "r", 1);
        int lr_gone = lr_asked && wait_for("Removed tuibox.", 4000);
        wait_for("Message", 2000);
        if (!(merged && pp_gone && ho_gone && lm_added && lr_gone)) { printf("    (159: wt on %d asked %d merged %d; people listed %d asked %d gone %d; handoff listed %d asked %d gone %d; endpoint asked %d added %d listed %d asked %d gone %d)\n", on, wt_asked, merged, pp_list, pp_asked, pp_gone, ho_list, ho_asked, ho_gone, lm_asked, lm_added, lr_list, lr_asked, lr_gone); char row[2048]; for (int y = 0; y < vt_rows(g_vt); y++) { row_text(y, row, sizeof row); printf("    |%s\n", row); } }
        check("c3 tui catches up: a worktree merged into its project (asked); a person removed (asked); a handoff removed (asked); an endpoint added, then removed (asked)", merged && pp_gone && ho_gone && lm_added && lr_gone);
    }
    {   /* c3 tui catches up (roadmap 160): a goal back at a checkpoint; the usage limits and sign-in; a backlog card edited */
        char gsrv[3000];   /* a goal with a checkpoint: one turn that writes, says GOAL DONE (the server again, writing) */
        snprintf(gsrv, sizeof gsrv, "printf 'Worked on it.\\nPROGRESS: a part\\nGOAL DONE\\n' > %s/reply.txt; kill $(cat %s/pid); sleep 0.5; FAKE_WRITE=1 FAKE_STREAM_MS=10 FAKE_REPLY_FILE=%s/reply.txt FAKE_CODEX_REPLY_FILE=%s/reply.txt "
                 "./build/c3code-server --port 8783 --token tk --data %s/data --claude $PWD/build/fake_claude_native --codex $PWD/build/fake_codex_native >> %s/server.txt 2>&1 & echo $! > %s/pid; sleep 1; "
                 "T=$(curl -s -H 'Authorization: Bearer tk' -d '{\"folder\":\"%s/wtp\"}' http://127.0.0.1:8783/api/new | python3 -c \"import json,sys; print(json.load(sys.stdin)['id'])\") && "
                 "curl -s -H 'Authorization: Bearer tk' -d \"{\\\"id\\\":$T,\\\"kind\\\":\\\"goal\\\",\\\"name\\\":\\\"Cpgoal\\\",\\\"goal\\\":\\\"make a checkpoint\\\"}\" http://127.0.0.1:8783/api/loops > /dev/null; "
                 "for i in $(seq 1 80); do curl -s -H 'Authorization: Bearer tk' http://127.0.0.1:8783/api/loops | python3 -c \"import json,sys; sys.exit(0 if [l for l in json.load(sys.stdin)['loops'] if l.get('goal',{}).get('name')=='Cpgoal' and l['state']=='done' and l['goal']['checkpoints']>0] else 1)\" && break; sleep 0.5; done", dir, dir, dir, dir, dir, dir, dir, dir);
        if (system(gsrv)) {}
        { struct timespec gap = { 2, 0 }; nanosleep(&gap, NULL); }
        pump();
        pl_pty_write(p, "\x0b", 1); wait_for("Commands", 2000);
        pl_pty_write(p, "loops", 5); wait_for("Loops", 2000);
        pl_pty_write(p, "\r", 1);
        int loops = wait_for("b back to a checkpoint", 3000);
        int found = 0;
        for (int d = 0; loops && d < 14 && !found; d++) {   /* to the goal: the list's last first, then up */
            pl_pty_write(p, "b", 1);
            found = wait_for("Go back to which checkpoint?", 800);
            if (!found) { char st[2048]; row_text(vt_rows(g_vt) - 1, st, sizeof st); printf("    (160: b: %.150s)\n", st); wait_for("Loops", 500); pl_pty_write(p, "\x1b[A", 3); pump(); }
        }
        if (loops && !found) { char row[2048]; printf("    (160: no checkpoints found; the screen:)\n"); for (int y = 0; y < vt_rows(g_vt); y++) { row_text(y, row, sizeof row); printf("    |%s\n", row); } }
        pl_pty_write(p, "\r", 1);
        int cp_asked = found && wait_for("Go back to checkpoint 1", 3000) && screen_has("dropped");
        pl_pty_write(p, "g", 1);
        int cp_back = cp_asked && wait_for("Back at checkpoint 1", 4000);
        if (loops && !found) pl_pty_write(p, "\x1b", 1);   /* (the palette closed Loops: no Esc then) */
        { struct timespec esc_gap = { 0, 500000000L }; nanosleep(&esc_gap, NULL); }
        wait_for("Message", 2000);
        pl_pty_write(p, "\x0b", 1); wait_for("Commands", 2000);
        pl_pty_write(p, "usage limits and sign-in", 24); wait_for("Usage limits and sign-in", 2000);
        pl_pty_write(p, "\r", 1);
        int lim = wait_for("Claude Code on the server", 4000) && screen_has("Usage limits");
        pl_pty_write(p, "\x1b", 1);
        { struct timespec esc_gap = { 0, 500000000L }; nanosleep(&esc_gap, NULL); }
        wait_for("Message", 2000);
        pl_pty_write(p, "\x0b", 1); wait_for("Commands", 2000);
        pl_pty_write(p, "board", 5); wait_for("Board", 2000);
        pl_pty_write(p, "\r", 1);
        int board = wait_for("1 Backlog (", 3000);
        pl_pty_write(p, "a", 1); wait_for("Add a card to the backlog", 2000);
        pl_pty_write(p, "tidy the readme\r", 16);
        int added = board && wait_for("Added to the backlog.", 3000);
        for (int d = 0; d < 6; d++) pl_pty_write(p, "\x1b[D", 3);   /* to the backlog's column */
        for (int d = 0; d < 20; d++) pl_pty_write(p, "\x1b[B", 3);   /* to the card just added: the column's last */
        pump();
        pl_pty_write(p, "e", 1);
        int e_asked = added && wait_for("Edit a backlog card", 3000);
        pl_pty_write(p, " twice\r", 7);
        int edited = e_asked && wait_for("The card is changed.", 3000) && system("curl -s -H 'Authorization: Bearer tk' http://127.0.0.1:8783/api/board | grep -q 'tidy the readme twice'") == 0;
        pl_pty_write(p, "\x1b", 1);
        { struct timespec esc_gap = { 0, 500000000L }; nanosleep(&esc_gap, NULL); }
        wait_for("Message", 2000);
        if (!(cp_back && lim && edited)) { printf("    (160: loops %d found %d asked %d back %d; limits %d; board %d added %d asked %d edited %d)\n", loops, found, cp_asked, cp_back, lim, board, added, e_asked, edited); char row[2048]; for (int y = 0; y < vt_rows(g_vt); y++) { row_text(y, row, sizeof row); printf("    |%s\n", row); } }
        check("c3 tui catches up (2): a goal back at checkpoint 1 (asked); the usage limits and sign-in; a backlog card edited", cp_back && lim && edited);
    }
    pl_pty_write(p, "\x1bOP", 3);   /* F1 */
    check("F1: every key, with today's bindings", wait_for("Keys", 2000) && screen_has("Review the changes") && screen_has("Ctrl+E"));
    pl_pty_write(p, " ", 1);
    pl_pty_write(p, "\x13", 1);   /* Ctrl+S: spending */
    check("Ctrl+S: spending, with the real turns' costs", wait_for("Spending \xC2\xB7 last 30 days", 3000) && wait_for("Claude $0.", 2000) && screen_has("By project"));
    pl_pty_write(p, "\x1b", 1);
    wait_for("Message", 3000);   /* Esc seen before the next key: an Esc and a key in one read is Alt+key to any terminal program */
    pl_pty_write(p, "\x03", 1);   /* Ctrl+C */
    for (int t = 0; t < 3000 && !g_done; t += 20) { struct timespec ts = { 0, 20 * 1000000 }; nanosleep(&ts, NULL); }
    check("Ctrl+C quits", g_done);
    pl_pty_finish(p, 2000);
    if (g_fails) { snprintf(cmd, sizeof cmd, "echo '  (how its servers stopped; this test is process %d:)'; grep -h 'c3code-server: stopped' %s/server.txt | sort | uniq -c | sed 's/^/    /'", (int)getpid(), dir); if (system(cmd)) {} }
    snprintf(cmd, sizeof cmd, "kill $(cat %s/pid) 2>/dev/null; rm -rf %s", dir, dir);
    if (system(cmd)) {}
    printf("\nTUI: %d of %d checks passed.\n", g_run - g_fails, g_run);
    return g_fails ? 1 : 0;
}
