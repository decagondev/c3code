/* c3code platform: the operating-system services the portable core needs. UTF-8 everywhere.
 * Implementations: platform/win32 (the app) and platform/posix (native builds and tests). */
#ifndef C3_PLATFORM_H
#define C3_PLATFORM_H
#include <stddef.h>

/* Run a command line in cwd (NULL: the current folder), stdout and stderr together, at most cap bytes, killed after ms
 * milliseconds. env: extra "NAME=value" strings (NULL-terminated array, or NULL). Returns the output (free it), or NULL
 * if it couldn't start; *exit_code gets the exit code. */
char *pl_run(const char *cmdline, const char *cwd, const char *const *env, size_t cap, unsigned ms, int *exit_code);
/* The same, with the output's length: for output with NULs in it (git ... -z). */
unsigned long long pl_now_ms(void);   /* a monotonic clock in milliseconds (for timings) */
unsigned long long pl_wall_ms(void);  /* the time of day: milliseconds since 1970 (UTC), for records others read (traces) */
char *pl_run_len(const char *cmdline, const char *cwd, const char *const *env, size_t cap, unsigned ms, int *exit_code, size_t *len);
/* A command line for the system's shell (cmd.exe on Windows, /bin/sh elsewhere): a project's own check, a plugin's
 * command, as you'd type it. env as pl_run's. */
char *pl_run_shell(const char *line, const char *cwd, const char *const *env, size_t cap, unsigned ms, int *exit_code);

/* Find a program ("git") on the PATH, or where it's usually installed; 1 if found. */
int pl_find_program(const char *name, char *out, size_t cap);

/* The path separator, and a fresh path in the temp folder (nothing is created). */
char pl_sep(void);
void pl_temp_path(const char *prefix, const char *ext, char *out, size_t cap);

/* Files: read (free it; *len may be NULL), write, copy, delete, exists. 1 = success. A copy keeps the source's
 * modification time: git decides whether files changed from the index's timestamps, so a checkpoint's copied index
 * must look exactly as old as the real one. */
char *pl_read_file(const char *path, size_t *len);
/* up to max bytes from offset (a new string, NUL-ended); *size: the file's whole size (-1: it isn't there) */
char *pl_read_file_at(const char *path, long long offset, size_t max, size_t *len, long long *size);
int pl_write_file(const char *path, const char *data, size_t len);
int pl_copy_file(const char *from, const char *to);
int pl_delete_file(const char *path);
int pl_move_file(const char *from, const char *to);   /* renamed over `to` if it's there: whole, or not at all */
int pl_exists(const char *path);
/* A folder's entries (not "." or ".."), the folders only if dirs_only: *names gets them (free each, then the array);
 * how many, or -1 if it can't be read. */
int pl_list_dir(const char *dir, int dirs_only, char ***names);
int pl_make_dir(const char *dir);   /* 1 if it's there now */
int pl_remove_dir(const char *dir);   /* an empty folder; 1 if it's gone */

/* ---------- long-running processes (the agents) ---------- */

typedef struct PlProc PlProc;
typedef void (*pl_line_fn)(void *ctx, const char *line);   /* each output line, without the newline (a background thread) */
typedef void (*pl_done_fn)(void *ctx);                      /* the output closed: the process ended (a background thread) */

/* Start a command line in cwd with pipes. Output lines (stdout, and stderr unless stderr_path names a file to send it
 * to) go to on_line; on_done once the output ends. The process and anything it starts are killed together. Returns
 * NULL (and a message in err) if it couldn't start. */
PlProc *pl_proc_start(const char *cmdline, const char *cwd, const char *stderr_path, pl_line_fn on_line, pl_done_fn on_done,
                      void *ctx, char *err, size_t errcap);
int pl_proc_write(PlProc *p, const char *data, size_t len);   /* to its stdin; 1 = written */
void pl_proc_close_input(PlProc *p);                         /* end of its stdin */
void pl_proc_kill(PlProc *p);                                /* the whole process tree */
int pl_proc_finish(PlProc *p, unsigned wait_ms);             /* wait for it, free everything; its exit code */

/* ---------- threads, and the main loop ---------- */

void pl_thread_start(void (*fn)(void *arg), void *arg);   /* a detached background thread */

/* Run fn(arg) on the main thread, soon (safe from any thread). Returns 0 if it couldn't be queued. Needs pl_init(). */
int pl_post_main(void (*fn)(void *arg), void *arg);
void pl_init(void);   /* once, on the main thread, before the main loop */

/* ---------- the desktop ---------- */

char *pl_clipboard_text(void);           /* the clipboard's text (free it), or NULL */
int pl_clipboard_set(const char *text);  /* 1 = done */
int pl_open(const char *target);         /* a URL, file or folder, in its default app; 1 = done */

/* ---------- networking (the remote page) ---------- */

typedef struct PlSock PlSock;
/* Listen on a TCP port: only this machine (any_address 0) or the network too (1). NULL and a message on failure. */
PlSock *pl_tcp_listen(int port, int any_address, char *err, size_t errcap);
PlSock *pl_tcp_accept(PlSock *listener);
PlSock *pl_tcp_connect(const char *host, int port, char *err, size_t errcap);   /* a connection out (an HTTP client) */                     /* blocks; NULL once the listener is closed */
int pl_sock_recv(PlSock *s, char *buf, int cap, unsigned ms); /* bytes read; 0: closed; -1: error or timeout */
int pl_sock_send(PlSock *s, const char *buf, size_t n);      /* 1 = all sent */
void pl_sock_close(PlSock *s);                               /* closing a listener wakes pl_tcp_accept */
int pl_lan_address(char *out, size_t cap);                   /* this machine's address on the network (IPv4); 1 if found */

typedef struct PlSem PlSem;   /* one thread waits until another says go */
PlSem *pl_sem_new(void);
void pl_sem_wait(PlSem *s);
int pl_sem_wait_ms(PlSem *s, unsigned ms);   /* 1 if it was posted in time */
void pl_sem_post(PlSem *s);
void pl_sem_free(PlSem *s);

void pl_random(void *buf, size_t n);   /* cryptographically random bytes */

/* ---------- pseudo-terminals (the terminal's full-screen mode) ---------- */

typedef struct PlPty PlPty;
typedef void (*pl_data_fn)(void *ctx, const char *data, size_t n);   /* raw output, as it comes (a background thread) */
int pl_pty_available(void);   /* this system has pseudo-terminals (Windows: ConPTY, Windows 10 1809 and later) */
PlPty *pl_pty_start(const char *cmdline, const char *cwd, int cols, int rows, pl_data_fn on_data, pl_done_fn on_done,
                    void *ctx, char *err, size_t errcap);
int pl_pty_write(PlPty *p, const char *data, size_t n);
void pl_pty_resize(PlPty *p, int cols, int rows);
void pl_pty_kill(PlPty *p);
int pl_pty_finish(PlPty *p, unsigned wait_ms);   /* wait, free; the exit code */

/* ---------- HTTPS (and HTTP) requests: Windows' WinHTTP; POSIX: the system's curl ---------- */

/* One request. headers: "Name: value" lines separated by \n (may be NULL). The response body (a new string), with its
 * status; NULL with err if it couldn't be made. */
char *pl_https_request(const char *method, const char *url, const char *headers, const char *body, int *status, char *err, size_t errcap);
/* ...with a body that may hold zero bytes (protobuf), and the response's length */
char *pl_https_request_bin(const char *method, const char *url, const char *headers, const void *body, size_t body_len, int *status, char *err, size_t errcap, size_t *resp_len);
int pl_https_download(const char *url, const char *path, int *status, char *err, size_t errcap);   /* GET to a file (binary-safe); 1 = done */

/* ---------- secrets at rest: Windows' DPAPI (only this Windows account can read them back); POSIX: as given ---------- */

/* Seal a secret for this user. Windows: DPAPI (a base64 string). Linux / macOS: the system keyring (secret-tool / the
 * Keychain), returning a reference ("keyring:<id>"); NULL if there's no keyring: never plain text. */
char *pl_protect(const char *plain);
char *pl_unprotect(const char *sealed);  /* the plain text (a new string), or NULL */

/* ---------- the terminal (the TUI) ----------
 * Raw input as VT bytes on every platform (Windows: the console's VT input mode), the alternate screen, bracketed paste and
 * SGR mouse reports; tui/keys turns the bytes into keys. */
int pl_term_open(void);                   /* 1 if this is a terminal that can do it (an old Windows console can't) */
void pl_term_close(void);                 /* everything back as it was */
int pl_term_size(int *cols, int *rows);
int pl_term_read(char *buf, int cap, unsigned ms, int *resized);   /* bytes read (0: none in ms); *resized: the size changed */
int pl_term_write(const char *s, size_t n);

#endif
