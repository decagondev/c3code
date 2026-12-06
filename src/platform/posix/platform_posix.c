/* c3code platform, POSIX (see platform/platform.h): native builds and the unit tests. */
#define _XOPEN_SOURCE 700   /* POSIX 2008 + putenv */
#include "platform/platform.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <sys/stat.h>
#include <dirent.h>
#include <sys/ioctl.h>
#include <termios.h>
#include <poll.h>
#include <signal.h>
#include <time.h>
#include <fcntl.h>
#include <errno.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <netdb.h>
#include <sys/time.h>
#include <sys/ioctl.h>
#include <pty.h>

static char *run_core(const char *cmdline, const char *cwd, const char *const *env, size_t cap, unsigned ms, int *exit_code, size_t *len_out)
{
    if (exit_code) *exit_code = -1;
    int fd[2];
    if (pipe(fd)) return NULL;
    pid_t pid = fork();
    if (pid < 0) { close(fd[0]); close(fd[1]); return NULL; }
    if (pid == 0) {
        dup2(fd[1], 1); dup2(fd[1], 2);
        close(fd[0]); close(fd[1]);
        int nul = open("/dev/null", O_RDONLY);
        if (nul >= 0) { dup2(nul, 0); close(nul); }
        if (cwd && chdir(cwd)) _exit(127);
        for (int i = 0; env && env[i]; i++) putenv((char *)env[i]);
        execl("/bin/sh", "sh", "-c", cmdline, (char *)NULL);
        _exit(127);
    }
    close(fd[1]);
    fcntl(fd[0], F_SETFL, O_NONBLOCK);
    char *buf = malloc(cap + 1);
    size_t len = 0;
    struct timespec t0, now;
    clock_gettime(CLOCK_MONOTONIC, &t0);
    int status = 0, done = 0;
    for (;;) {
        char tmp[4096];
        ssize_t got = read(fd[0], tmp, sizeof tmp);
        if (got > 0) { if (len < cap) { size_t k = (size_t)got < cap - len ? (size_t)got : cap - len; memcpy(buf + len, tmp, k); len += k; } continue; }
        if (got == 0) break;   /* closed */
        if (!done && waitpid(pid, &status, WNOHANG) == pid) done = 1;
        clock_gettime(CLOCK_MONOTONIC, &now);
        if ((unsigned)((now.tv_sec - t0.tv_sec) * 1000 + (now.tv_nsec - t0.tv_nsec) / 1000000) > ms) { kill(pid, SIGKILL); break; }
        struct timespec nap = { 0, 10 * 1000000 };
        nanosleep(&nap, NULL);
    }
    buf[len] = 0;
    if (len_out) *len_out = len;
    close(fd[0]);
    if (!done) waitpid(pid, &status, 0);
    if (exit_code) *exit_code = WIFEXITED(status) ? WEXITSTATUS(status) : 1;
    return buf;
}

char *pl_run(const char *cmdline, const char *cwd, const char *const *env, size_t cap, unsigned ms, int *exit_code)
{
    return run_core(cmdline, cwd, env, cap, ms, exit_code, NULL);
}

char *pl_run_shell(const char *line, const char *cwd, const char *const *env, size_t cap, unsigned ms, int *exit_code)
{
    return run_core(line, cwd, env, cap, ms, exit_code, NULL);   /* run_core goes through /bin/sh -c */
}

int pl_list_dir(const char *dir, int dirs_only, char ***names)
{
    *names = NULL;
    DIR *d = opendir(dir);
    if (!d) return -1;
    int n = 0, cap = 0;
    struct dirent *e;
    while ((e = readdir(d))) {
        if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue;
        if (dirs_only) {
            size_t pl = strlen(dir) + strlen(e->d_name) + 2;
            char *p = malloc(pl);
            snprintf(p, pl, "%s/%s", dir, e->d_name);
            struct stat st;
            int isdir = !stat(p, &st) && S_ISDIR(st.st_mode);
            free(p);
            if (!isdir) continue;
        }
        if (n == cap) { cap = cap ? cap * 2 : 16; *names = realloc(*names, (size_t)cap * sizeof **names); }
        (*names)[n++] = strdup(e->d_name);
    }
    closedir(d);
    return n;
}

int pl_remove_dir(const char *dir) { return rmdir(dir) == 0; }

int pl_make_dir(const char *dir)
{
    mkdir(dir, 0755);
    struct stat st;
    return !stat(dir, &st) && S_ISDIR(st.st_mode);
}

char *pl_run_len(const char *cmdline, const char *cwd, const char *const *env, size_t cap, unsigned ms, int *exit_code, size_t *len)
{
    return run_core(cmdline, cwd, env, cap, ms, exit_code, len);
}

int pl_find_program(const char *name, char *out, size_t cap)
{
    const char *path = getenv("PATH");
    if (!path) return 0;
    char *copy = strdup(path), *save = NULL;
    for (char *dir = strtok_r(copy, ":", &save); dir; dir = strtok_r(NULL, ":", &save)) {
        snprintf(out, cap, "%s/%s", dir, name);
        if (access(out, X_OK) == 0) { free(copy); return 1; }
    }
    free(copy);
    return 0;
}

char pl_sep(void) { return '/'; }

void pl_temp_path(const char *prefix, const char *ext, char *out, size_t cap)
{
    static unsigned counter;
    const char *dir = getenv("TMPDIR");
    snprintf(out, cap, "%s/%s-%ld-%u%s", dir && *dir ? dir : "/tmp", prefix, (long)getpid(), ++counter, ext ? ext : "");
}

char *pl_read_file(const char *path, size_t *len)
{
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    char *b = malloc((size_t)(n > 0 ? n : 0) + 1);
    size_t got = n > 0 ? fread(b, 1, (size_t)n, f) : 0;
    b[got] = 0;
    fclose(f);
    if (len) *len = got;
    return b;
}

char *pl_read_file_at(const char *path, long long offset, size_t max, size_t *len, long long *size)
{
    if (len) *len = 0;
    if (size) *size = -1;
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseeko(f, 0, SEEK_END);
    long long n = (long long)ftello(f);
    if (size) *size = n;
    if (offset < 0 || offset > n) offset = n;
    size_t want = (size_t)(n - offset) < max ? (size_t)(n - offset) : max;
    char *b = malloc(want + 1);
    fseeko(f, offset, SEEK_SET);
    size_t got = want ? fread(b, 1, want, f) : 0;
    b[got] = 0;
    fclose(f);
    if (len) *len = got;
    return b;
}

int pl_write_file(const char *path, const char *data, size_t len)
{
    FILE *f = fopen(path, "wb");
    if (!f) return 0;
    size_t put = fwrite(data, 1, len, f);
    fclose(f);
    return put == len;
}

int pl_copy_file(const char *from, const char *to)   /* keeps the times: git's copied index depends on it */
{
    size_t n;
    struct stat st;
    if (stat(from, &st)) return 0;
    char *d = pl_read_file(from, &n);
    if (!d) return 0;
    int ok = pl_write_file(to, d, n);
    free(d);
    if (ok) {
        struct timespec times[2] = { st.st_atim, st.st_mtim };
        utimensat(AT_FDCWD, to, times, 0);
    }
    return ok;
}

int pl_delete_file(const char *path) { return unlink(path) == 0; }
int pl_move_file(const char *from, const char *to) { return rename(from, to) == 0; }
int pl_exists(const char *path) { struct stat st; return stat(path, &st) == 0; }

/* ---------- long-running processes ---------- */

#include <pthread.h>

struct PlProc {
    pid_t pid;
    int in_w, out_r;
    pthread_t reader;
    int has_reader;
    pl_line_fn on_line;
    pl_done_fn on_done;
    void *ctx;
};

static void *proc_reader(void *arg)
{
    PlProc *p = arg;
    char buf[8192];
    size_t cap = 16384, len = 0;
    char *line = malloc(cap);
    ssize_t n;
    while ((n = read(p->out_r, buf, sizeof buf)) > 0 || (n < 0 && errno == EINTR)) {
        for (ssize_t i = 0; i < n; i++) {
            char c = buf[i];
            if (c == '\n') {
                if (len && line[len - 1] == '\r') len--;
                line[len] = 0;
                if (len && p->on_line) p->on_line(p->ctx, line);
                len = 0;
            } else {
                if (len + 2 >= cap) { cap *= 2; line = realloc(line, cap); }
                line[len++] = c;
            }
        }
    }
    if (len && p->on_line) { line[len] = 0; p->on_line(p->ctx, line); }
    free(line);
    if (p->on_done) p->on_done(p->ctx);
    return NULL;
}

PlProc *pl_proc_start(const char *cmdline, const char *cwd, const char *stderr_path, pl_line_fn on_line, pl_done_fn on_done,
                      void *ctx, char *err, size_t errcap)
{
    int in[2], out[2];
    if (err && errcap) err[0] = 0;
    if (pipe(in)) return NULL;
    if (pipe(out)) { close(in[0]); close(in[1]); return NULL; }
    pid_t pid = fork();
    if (pid < 0) { close(in[0]); close(in[1]); close(out[0]); close(out[1]); if (err) snprintf(err, errcap, "fork failed"); return NULL; }
    if (pid == 0) {
        setpgid(0, 0);   /* its own group: killed together */
        dup2(in[0], 0); dup2(out[1], 1);
        int e = stderr_path ? open(stderr_path, O_WRONLY | O_CREAT | O_TRUNC, 0644) : -1;
        dup2(e >= 0 ? e : out[1], 2);
        if (e >= 0) close(e);
        close(in[0]); close(in[1]); close(out[0]); close(out[1]);
        if (cwd && chdir(cwd)) _exit(127);
        execl("/bin/sh", "sh", "-c", cmdline, (char *)NULL);
        _exit(127);
    }
    setpgid(pid, pid);
    close(in[0]);
    close(out[1]);
    PlProc *p = calloc(1, sizeof *p);
    p->pid = pid;
    p->in_w = in[1];
    p->out_r = out[0];
    p->on_line = on_line;
    p->on_done = on_done;
    p->ctx = ctx;
    p->has_reader = pthread_create(&p->reader, NULL, proc_reader, p) == 0;
    return p;
}

int pl_proc_write(PlProc *p, const char *data, size_t len)
{
    if (!p || p->in_w < 0) return 0;
    size_t put = 0;
    while (put < len) { ssize_t k = write(p->in_w, data + put, len - put); if (k <= 0) return 0; put += (size_t)k; }
    return 1;
}

void pl_proc_close_input(PlProc *p) { if (p && p->in_w >= 0) { close(p->in_w); p->in_w = -1; } }
void pl_proc_kill(PlProc *p) { if (p && p->pid > 0) kill(-p->pid, SIGKILL); }

int pl_proc_finish(PlProc *p, unsigned wait_ms)
{
    if (!p) return -1;
    (void)wait_ms;
    if (p->has_reader) pthread_join(p->reader, NULL);
    int status = 0;
    waitpid(p->pid, &status, 0);
    if (p->in_w >= 0) close(p->in_w);
    close(p->out_r);
    free(p);
    return WIFEXITED(status) ? WEXITSTATUS(status) : 1;
}

/* ---------- threads, and the main loop ---------- */

typedef struct { void (*fn)(void *); void *arg; } Job;
static void *thread_trampoline(void *a) { Job j = *(Job *)a; free(a); j.fn(j.arg); return NULL; }

void pl_thread_start(void (*fn)(void *arg), void *arg)
{
    Job *j = malloc(sizeof *j);
    j->fn = fn;
    j->arg = arg;
    pthread_t t;
    if (pthread_create(&t, NULL, thread_trampoline, j) == 0) pthread_detach(t); else { free(j); fn(arg); }
}

/* No GUI main loop here: posts queue up until pl_run_posted() runs them (the tests call it). */
static pthread_mutex_t g_post_lock = PTHREAD_MUTEX_INITIALIZER;
static Job g_posted[1024];
static int g_nposted;

void pl_init(void) {}

int pl_post_main(void (*fn)(void *arg), void *arg)
{
    pthread_mutex_lock(&g_post_lock);
    int ok = g_nposted < 1024;
    if (ok) g_posted[g_nposted++] = (Job){ fn, arg };
    pthread_mutex_unlock(&g_post_lock);
    return ok;
}

int pl_run_posted(void)   /* POSIX only: run what was posted; how many */
{
    pthread_mutex_lock(&g_post_lock);
    int n = g_nposted;
    Job copy[1024];
    memcpy(copy, g_posted, (size_t)n * sizeof *copy);
    g_nposted = 0;
    pthread_mutex_unlock(&g_post_lock);
    for (int i = 0; i < n; i++) copy[i].fn(copy[i].arg);
    return n;
}

/* ---------- the desktop (a headless build has none) ---------- */

char *pl_clipboard_text(void) { return NULL; }
int pl_clipboard_set(const char *text) { (void)text; return 0; }
int pl_open(const char *target) { (void)target; return 0; }

/* ---------- networking ---------- */

struct PlSock { int fd; };

static void no_inherit(int fd)   /* a socket the processes we start don't get: one that outlived us would keep the port (c3code-server couldn't start again) */
{
    int f = fcntl(fd, F_GETFD);
    if (f >= 0) fcntl(fd, F_SETFD, f | FD_CLOEXEC);
}

PlSock *pl_tcp_listen(int port, int any_address, char *err, size_t errcap)
{
    int s = socket(AF_INET, SOCK_STREAM, 0);
    if (s < 0) { snprintf(err, errcap, "socket failed"); return NULL; }
    no_inherit(s);
    int one = 1;
    setsockopt(s, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
    struct sockaddr_in a;
    memset(&a, 0, sizeof a);
    a.sin_family = AF_INET;
    a.sin_port = htons((unsigned short)port);
    a.sin_addr.s_addr = htonl(any_address ? INADDR_ANY : INADDR_LOOPBACK);
    if (bind(s, (struct sockaddr *)&a, sizeof a) || listen(s, 16)) { snprintf(err, errcap, "port %d is in use or not allowed", port); close(s); return NULL; }
    PlSock *p = calloc(1, sizeof *p);
    p->fd = s;
    return p;
}

PlSock *pl_tcp_connect(const char *host, int port, char *err, size_t errcap)
{
    if (err && errcap) err[0] = 0;
    struct addrinfo hints, *res = NULL;
    memset(&hints, 0, sizeof hints);
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_STREAM;
    char ps[16];
    snprintf(ps, sizeof ps, "%d", port);
    if (getaddrinfo(host, ps, &hints, &res) || !res) { if (err) snprintf(err, errcap, "can't find %s", host); return NULL; }
    int s = socket(res->ai_family, res->ai_socktype, res->ai_protocol);
    if (s >= 0) no_inherit(s);
    if (s < 0 || connect(s, res->ai_addr, res->ai_addrlen)) {
        if (err) snprintf(err, errcap, "can't connect to %s:%d", host, port);
        if (s >= 0) close(s);
        freeaddrinfo(res);
        return NULL;
    }
    freeaddrinfo(res);
    PlSock *c = calloc(1, sizeof *c);
    c->fd = s;
    return c;
}

PlSock *pl_tcp_accept(PlSock *l)
{
    int c = accept(l->fd, NULL, NULL);
    if (c < 0) return NULL;
    no_inherit(c);
    PlSock *p = calloc(1, sizeof *p);
    p->fd = c;
    return p;
}

int pl_sock_recv(PlSock *s, char *buf, int cap, unsigned ms)
{
    struct timeval tv = { (time_t)(ms / 1000), (suseconds_t)((ms % 1000) * 1000) };
    setsockopt(s->fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);
    ssize_t n = recv(s->fd, buf, (size_t)cap, 0);
    return n < 0 ? -1 : (int)n;
}

int pl_sock_send(PlSock *s, const char *buf, size_t n)
{
    while (n) { ssize_t k = send(s->fd, buf, n, MSG_NOSIGNAL); if (k <= 0) return 0; buf += k; n -= (size_t)k; }
    return 1;
}

void pl_sock_close(PlSock *s) { if (!s) return; shutdown(s->fd, SHUT_RDWR); close(s->fd); free(s); }

int pl_lan_address(char *out, size_t cap)
{
    char host[256];
    if (gethostname(host, sizeof host)) return 0;
    struct addrinfo hint, *res = NULL;
    memset(&hint, 0, sizeof hint);
    hint.ai_family = AF_INET;
    if (getaddrinfo(host, NULL, &hint, &res)) return 0;
    int ok = 0;
    for (struct addrinfo *a = res; a && !ok; a = a->ai_next) {
        const unsigned char *b = (const unsigned char *)&((const struct sockaddr_in *)a->ai_addr)->sin_addr;
        if (b[0] == 127) continue;
        snprintf(out, cap, "%u.%u.%u.%u", b[0], b[1], b[2], b[3]);
        ok = 1;
    }
    freeaddrinfo(res);
    return ok;
}

struct PlSem { pthread_mutex_t m; pthread_cond_t c; int n; };
PlSem *pl_sem_new(void) { PlSem *s = calloc(1, sizeof *s); pthread_mutex_init(&s->m, NULL); pthread_cond_init(&s->c, NULL); return s; }
void pl_sem_wait(PlSem *s) { pthread_mutex_lock(&s->m); while (!s->n) pthread_cond_wait(&s->c, &s->m); s->n--; pthread_mutex_unlock(&s->m); }
int pl_sem_wait_ms(PlSem *s, unsigned ms)
{
    struct timespec until;
    clock_gettime(CLOCK_REALTIME, &until);
    until.tv_sec += ms / 1000; until.tv_nsec += (long)(ms % 1000) * 1000000L;
    if (until.tv_nsec >= 1000000000L) { until.tv_sec++; until.tv_nsec -= 1000000000L; }
    pthread_mutex_lock(&s->m);
    int r = 0;
    while (!s->n && r != ETIMEDOUT) r = pthread_cond_timedwait(&s->c, &s->m, &until);
    int got = s->n > 0;
    if (got) s->n--;
    pthread_mutex_unlock(&s->m);
    return got;
}
void pl_sem_post(PlSem *s) { pthread_mutex_lock(&s->m); s->n++; pthread_cond_signal(&s->c); pthread_mutex_unlock(&s->m); }
void pl_sem_free(PlSem *s) { if (s) { pthread_mutex_destroy(&s->m); pthread_cond_destroy(&s->c); free(s); } }

void pl_random(void *buf, size_t n)
{
    FILE *f = fopen("/dev/urandom", "rb");
    size_t got = f ? fread(buf, 1, n, f) : 0;
    if (f) fclose(f);
    for (size_t i = got; i < n; i++) ((unsigned char *)buf)[i] = (unsigned char)rand();
}

static void io_trace(const char *where, int err, size_t left)   /* C3_IO_TRACE: a write that failed, and why (finding a stall) */
{
    const char *f = getenv("C3_IO_TRACE");
    if (!f || !*f) return;
    FILE *o = fopen(f, "a");
    if (o) { fprintf(o, "%s: errno %d (%s), %zu bytes left\n", where, err, strerror(err), left); fclose(o); }
}

/* ---------- pseudo-terminals: forkpty ---------- */

int pl_pty_available(void) { return 1; }

struct PlPty { pid_t pid; int fd; pthread_t reader; int has_reader; pl_data_fn on_data; pl_done_fn on_done; void *ctx; };

static void *pty_reader(void *arg)
{
    PlPty *p = arg;
    char buf[8192];
    ssize_t n;
    while ((n = read(p->fd, buf, sizeof buf)) > 0 || (n < 0 && errno == EINTR)) if (n > 0 && p->on_data) p->on_data(p->ctx, buf, (size_t)n);
    if (p->on_done) p->on_done(p->ctx);
    return NULL;
}

PlPty *pl_pty_start(const char *cmdline, const char *cwd, int cols, int rows, pl_data_fn on_data, pl_done_fn on_done,
                    void *ctx, char *err, size_t errcap)
{
    if (err && errcap) err[0] = 0;
    struct winsize ws;
    memset(&ws, 0, sizeof ws);
    ws.ws_col = (unsigned short)cols; ws.ws_row = (unsigned short)rows;
    int fd;
    pid_t pid = forkpty(&fd, NULL, NULL, &ws);
    if (pid < 0) { if (err) snprintf(err, errcap, "forkpty failed"); return NULL; }
    if (pid == 0) {
        setenv("TERM", "xterm-256color", 1);
        if (cwd && chdir(cwd)) _exit(127);
        execl("/bin/sh", "sh", "-c", cmdline, (char *)NULL);
        _exit(127);
    }
    PlPty *p = calloc(1, sizeof *p);
    p->pid = pid; p->fd = fd; p->on_data = on_data; p->on_done = on_done; p->ctx = ctx;
    p->has_reader = pthread_create(&p->reader, NULL, pty_reader, p) == 0;
    return p;
}

int pl_pty_write(PlPty *p, const char *data, size_t n)
{
    while (p && n) {   /* every key, always: one dropped (an interrupted write) is a key the app never sees */
        ssize_t k = write(p->fd, data, n);
        if (k < 0 && errno == EINTR) continue;
        if (k < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) { struct pollfd w = { p->fd, POLLOUT, 0 }; poll(&w, 1, 1000); continue; }
        if (k <= 0) { io_trace("pty write", k < 0 ? errno : 0, n); return 0; }
        data += k;
        n -= (size_t)k;
    }
    return p != NULL;
}
void pl_pty_resize(PlPty *p, int cols, int rows) { if (!p) return; struct winsize ws; memset(&ws, 0, sizeof ws); ws.ws_col = (unsigned short)cols; ws.ws_row = (unsigned short)rows; ioctl(p->fd, TIOCSWINSZ, &ws); }
void pl_pty_kill(PlPty *p) { if (p && p->pid > 0) kill(p->pid, SIGKILL); }

int pl_pty_finish(PlPty *p, unsigned wait_ms)
{
    if (!p) return -1;
    (void)wait_ms;
    int status = 0;
    waitpid(p->pid, &status, 0);
    if (p->has_reader) pthread_join(p->reader, NULL);
    close(p->fd);
    free(p);
    return WIFEXITED(status) ? WEXITSTATUS(status) : 1;
}

/* ---------- HTTPS: the system's curl (body and headers through files: nothing to quote) ---------- */

static int private_tmp(char *path, size_t cap, const char *tag, const void *data, size_t len)   /* only this user can read it (it may hold keys) */
{
    snprintf(path, cap, "/tmp/c3https_%s_XXXXXX", tag);
    int fd = mkstemp(path);
    if (fd < 0) return 0;
    const char *p = data;
    size_t put = 0;
    while (put < len) { ssize_t w = write(fd, p + put, len - put); if (w <= 0) break; put += (size_t)w; }
    close(fd);
    return put == len;
}

char *pl_https_request_bin(const char *method, const char *url, const char *headers, const void *body, size_t body_len, int *status, char *err, size_t errcap, size_t *resp_len)
{
    if (status) *status = 0;
    if (err && errcap) err[0] = 0;
    if (resp_len) *resp_len = 0;
    for (const char *c = url; *c; c++) if (*c == '\'' || *c == '"' || *c == ' ' || *c == '\\') { if (err) snprintf(err, errcap, "bad address"); return NULL; }
    char bf[64], hf[64], of[64];
    if (!private_tmp(bf, sizeof bf, "b", body ? body : "", body ? body_len : 0) || !private_tmp(hf, sizeof hf, "h", headers ? headers : "", headers ? strlen(headers) : 0)
        || !private_tmp(of, sizeof of, "o", "", 0)) { if (err) snprintf(err, errcap, "couldn't write a temporary file"); return NULL; }
    char cmd[2600];
    snprintf(cmd, sizeof cmd, "curl -sS -m 60 -X %s -H @%s %s%s -o %s -w '%%{http_code}' '%s'", method ? method : "GET", hf,
             body ? "--data-binary @" : "", body ? bf : "", of, url);
    int code = 0;
    char *st = pl_run(cmd, NULL, NULL, 4096, 70000, &code);
    char *out = NULL;
    if (code == 0 && st) { size_t n = 0; if (status) *status = atoi(st); out = pl_read_file(of, &n); if (!out) out = calloc(1, 1); if (resp_len) *resp_len = out ? n : 0; }
    else if (err) snprintf(err, errcap, "couldn't reach it (%.80s)", st ? st : "curl failed");
    free(st);
    unlink(bf); unlink(hf); unlink(of);
    return out;
}

char *pl_https_request(const char *method, const char *url, const char *headers, const char *body, int *status, char *err, size_t errcap)
{
    return pl_https_request_bin(method, url, headers, body, body ? strlen(body) : 0, status, err, errcap, NULL);
}

/* Secrets go to the system keyring (Linux: secret-tool, the Secret Service; macOS: security, the Keychain); what's
 * returned is only a reference, "keyring:<id>". The secret reaches the tool through a private temporary file, never a
 * command line (other users can read those). No keyring tool: nothing is sealed (NULL), rather than plain text. */
static int keyring_tool(char *out, size_t cap)
{
#ifdef __APPLE__
    return pl_find_program("security", out, cap);
#else
    return pl_find_program("secret-tool", out, cap);
#endif
}

static int private_temp(char *path, size_t cap, const char *content)   /* a 0600 file only we can read */
{
    const char *dir = getenv("XDG_RUNTIME_DIR");
    snprintf(path, cap, "%s/c3code-secret-XXXXXX", dir && *dir ? dir : "/tmp");
    int fd = mkstemp(path);
    if (fd < 0) return 0;
    fchmod(fd, 0600);
    size_t n = strlen(content);
    int ok = write(fd, content, n) == (ssize_t)n;
    close(fd);
    if (!ok) unlink(path);
    return ok;
}

char *pl_protect(const char *plain)
{
    char tool[1024];
    if (!plain || !keyring_tool(tool, sizeof tool)) return NULL;
    unsigned char rnd[16];
    FILE *u = fopen("/dev/urandom", "rb");
    if (!u || fread(rnd, 1, sizeof rnd, u) != sizeof rnd) { if (u) fclose(u); return NULL; }
    fclose(u);
    char id[33];
    for (int i = 0; i < 16; i++) snprintf(id + 2 * i, 3, "%02x", rnd[i]);
    char tmp[512], cmd[2048];
#ifdef __APPLE__
    size_t cap = strlen(plain) * 2 + 200;   /* security -i reads its command from the file: the secret quoted there */
    char *line = malloc(cap), *o = line;
    o += snprintf(o, cap, "add-generic-password -U -a c3code -s c3code-%s -w \"", id);
    for (const char *p = plain; *p; p++) { if (*p == '"' || *p == '\\') *o++ = '\\'; *o++ = *p; }
    snprintf(o, cap - (size_t)(o - line), "\"\n");
    int ok = private_temp(tmp, sizeof tmp, line);
    memset(line, 0, cap);
    free(line);
    if (!ok) return NULL;
    snprintf(cmd, sizeof cmd, "\"%s\" -i < \"%s\"", tool, tmp);
#else
    if (!private_temp(tmp, sizeof tmp, plain)) return NULL;
    snprintf(cmd, sizeof cmd, "\"%s\" store --label='c3code secret' application c3code id %s < \"%s\"", tool, id, tmp);
#endif
    int code = 1;
    free(pl_run(cmd, NULL, NULL, 1u << 14, 30000, &code));
    unlink(tmp);
    if (code != 0) return NULL;
    char *ref = malloc(48);
    snprintf(ref, 48, "keyring:%s", id);
    return ref;
}

char *pl_unprotect(const char *sealed)
{
    char tool[1024];
    if (!sealed || strncmp(sealed, "keyring:", 8) || strlen(sealed) != 8 + 32 || !keyring_tool(tool, sizeof tool)) return NULL;
    for (const char *p = sealed + 8; *p; p++) if (!((*p >= '0' && *p <= '9') || (*p >= 'a' && *p <= 'f'))) return NULL;   /* an id, nothing else */
    char cmd[1200];
#ifdef __APPLE__
    snprintf(cmd, sizeof cmd, "\"%s\" find-generic-password -a c3code -s c3code-%s -w", tool, sealed + 8);
#else
    snprintf(cmd, sizeof cmd, "\"%s\" lookup application c3code id %s", tool, sealed + 8);
#endif
    int code = 1;
    char *o = pl_run(cmd, NULL, NULL, 1u << 16, 30000, &code);
    if (!o || code != 0) { free(o); return NULL; }
    size_t L = strlen(o);
    if (L && o[L - 1] == '\n') o[--L] = 0;   /* security -w ends with a newline */
    return o;
}

int pl_https_download(const char *url, const char *path, int *status, char *err, size_t errcap)   /* through curl */
{
    char cmd[4096];
    int code;
    if (status) *status = 0;
    if (strchr(url, '\'') || strchr(path, '\'')) { if (err) snprintf(err, errcap, "unusual characters"); return 0; }
    snprintf(cmd, sizeof cmd, "curl -sSL --fail -o '%s' '%s'", path, url);
    free(pl_run(cmd, NULL, NULL, 1u << 16, 300000, &code));
    if (status) *status = code == 0 ? 200 : 0;
    if (code && err) snprintf(err, errcap, "download failed");
    return code == 0;
}

/* ---------- the terminal ---------- */

static struct termios g_term_orig;
static int g_term_on;
static volatile sig_atomic_t g_term_resized;
static const char k_term_enter[] = "\x1b[?1049h\x1b[?2004h\x1b[?1000h\x1b[?1002h\x1b[?1006h";   /* alternate screen, paste, mouse */
static const char k_term_leave[] = "\x1b[?1006l\x1b[?1002l\x1b[?1000l\x1b[?2004l\x1b[0m\x1b[?25h\x1b[?1049l";
static void on_winch(int s) { (void)s; g_term_resized = 1; }


int pl_term_write(const char *s, size_t n)
{
    size_t n0 = n;
    while (n) {   /* all of it, always: a frame cut short leaves the screen out of step with every frame after it */
        ssize_t k = write(1, s, n);
        if (k < 0) {
            if (errno == EINTR) continue;
            if (errno == EAGAIN || errno == EWOULDBLOCK) { struct pollfd w = { 1, POLLOUT, 0 }; poll(&w, 1, 1000); continue; }   /* full: wait, don't drop */
            io_trace("terminal write", errno, n);
            return 0;
        }
        s += k;
        n -= (size_t)k;
    }
    static unsigned long long total;   /* C3_IO_TRACE: how much went out, all told (against what arrived) */
    total += n0;
    const char *f = getenv("C3_IO_TRACE");
    if (f && *f) { FILE *o = fopen(f, "a"); if (o) { fprintf(o, "%llu terminal wrote %zu, %llu in all\n", (unsigned long long)pl_now_ms(), n0, total); fclose(o); } }
    return 1;
}

int pl_term_open(void)
{
    if (g_term_on) return 1;
    if (!isatty(0) || !isatty(1) || tcgetattr(0, &g_term_orig)) return 0;
    struct termios t = g_term_orig;
    t.c_iflag &= ~(tcflag_t)(BRKINT | ICRNL | INPCK | ISTRIP | IXON);
    t.c_cflag |= CS8;
    t.c_lflag &= ~(tcflag_t)(ECHO | ICANON | IEXTEN | ISIG);   /* Ctrl+C is a key like any other: the app decides */
    t.c_cc[VMIN] = 0;
    t.c_cc[VTIME] = 0;
    if (tcsetattr(0, TCSAFLUSH, &t)) return 0;
    struct sigaction sa;
    memset(&sa, 0, sizeof sa);
    sa.sa_handler = on_winch;
    sigaction(SIGWINCH, &sa, NULL);
    g_term_on = 1;
    pl_term_write(k_term_enter, sizeof k_term_enter - 1);
    return 1;
}

void pl_term_close(void)
{
    if (!g_term_on) return;
    pl_term_write(k_term_leave, sizeof k_term_leave - 1);
    tcsetattr(0, TCSAFLUSH, &g_term_orig);
    signal(SIGWINCH, SIG_DFL);
    g_term_on = 0;
}

int pl_term_size(int *cols, int *rows)
{
    struct winsize w;
    if (!ioctl(1, TIOCGWINSZ, &w) && w.ws_col && w.ws_row) { *cols = w.ws_col; *rows = w.ws_row; return 1; }
    *cols = 80; *rows = 24;
    return 0;
}

int pl_term_read(char *buf, int cap, unsigned ms, int *resized)
{
    if (resized) *resized = 0;
    struct pollfd p = { 0, POLLIN, 0 };
    int r = poll(&p, 1, (int)ms);
    if (g_term_resized) { g_term_resized = 0; if (resized) *resized = 1; }
    if (r <= 0) return 0;
    ssize_t n = read(0, buf, (size_t)cap);
    return n > 0 ? (int)n : 0;
}

unsigned long long pl_wall_ms(void) { struct timespec t; clock_gettime(CLOCK_REALTIME, &t); return (unsigned long long)t.tv_sec * 1000ull + (unsigned long long)(t.tv_nsec / 1000000); }
unsigned long long pl_now_ms(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (unsigned long long)t.tv_sec * 1000ull + (unsigned long long)(t.tv_nsec / 1000000); }
