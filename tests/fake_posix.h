/* The stand-in agents, natively (the headless server's tests): just the Windows calls they use, on POSIX. */
#ifndef FAKE_POSIX_H
#define FAKE_POSIX_H
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <pthread.h>
#define Sleep(ms) usleep((ms) * 1000)
#define WINAPI
#define FALSE 0
#define TRUE 1
#define INFINITE 0xFFFFFFFFu
#define WAIT_OBJECT_0 0
#define WAIT_TIMEOUT 258
#include <time.h>
#include <errno.h>
typedef long LONG; typedef unsigned long DWORD; typedef void *LPVOID;
typedef pthread_mutex_t CRITICAL_SECTION;
#define InitializeCriticalSection(m) pthread_mutex_init(m, NULL)
#define EnterCriticalSection pthread_mutex_lock
#define LeaveCriticalSection pthread_mutex_unlock
typedef struct { pthread_mutex_t m; pthread_cond_t c; int set; } FakeEvent, *HANDLE;
static HANDLE CreateEventW(void *a, int manual, int initial, void *n)
{ (void)a; (void)manual; (void)n; HANDLE e = calloc(1, sizeof *e); pthread_mutex_init(&e->m, NULL); pthread_cond_init(&e->c, NULL); e->set = initial; return e; }
static void ResetEvent(HANDLE e) { pthread_mutex_lock(&e->m); e->set = 0; pthread_mutex_unlock(&e->m); }
static void SetEvent(HANDLE e) { pthread_mutex_lock(&e->m); e->set = 1; pthread_cond_signal(&e->c); pthread_mutex_unlock(&e->m); }
static int WaitForSingleObject(HANDLE e, unsigned ms)
{
    struct timespec until;
    clock_gettime(CLOCK_REALTIME, &until);
    until.tv_sec += ms / 1000; until.tv_nsec += (long)(ms % 1000) * 1000000L;
    if (until.tv_nsec >= 1000000000L) { until.tv_sec++; until.tv_nsec -= 1000000000L; }
    pthread_mutex_lock(&e->m);
    int r = 0;
    while (!e->set && r != ETIMEDOUT) r = ms == INFINITE ? pthread_cond_wait(&e->c, &e->m) : pthread_cond_timedwait(&e->c, &e->m, &until);
    int got = e->set;
    e->set = 0;
    pthread_mutex_unlock(&e->m);
    return got ? WAIT_OBJECT_0 : WAIT_TIMEOUT;
}
#define InterlockedIncrement(p) __sync_add_and_fetch(p, 1)
#define InterlockedDecrement(p) __sync_sub_and_fetch(p, 1)
#define InterlockedExchange(p, v) __sync_lock_test_and_set(p, v)
#define InterlockedCompareExchange(p, v, c) __sync_val_compare_and_swap(p, c, v)
#define ExitProcess(code) exit(code)
#include <string.h>
#define _strdup strdup
static unsigned long GetTickCount(void) { struct timespec ts; clock_gettime(CLOCK_MONOTONIC, &ts); return (unsigned long)(ts.tv_sec * 1000 + ts.tv_nsec / 1000000); }
static char *GetCommandLineA(void)
{ static char b[8192]; FILE *f = fopen("/proc/self/cmdline", "rb"); size_t n = f ? fread(b, 1, sizeof b - 1, f) : 0; if (f) fclose(f);
  for (size_t i = 0; i < n; i++) if (!b[i]) b[i] = ' '; b[n] = 0; return b; }
static void CreateThread(void *a, int s, DWORD (*fn)(LPVOID), void *arg, int f, void *id)
{ (void)a; (void)s; (void)f; (void)id; pthread_t t; pthread_create(&t, NULL, (void *(*)(void *))fn, arg); pthread_detach(t); }
#endif
