/* h264_main.c - ihu30/h264 on this PC, with real threads: test_h264.py gives it a video, and the checksums say whether every picture is right.
 * h264_main FILE WORKERS HOW N: with picture N, HOW = cut: it is cut short, gone: it is not there, alone: the settings come once more before it, on their own;
 * stop: the decoder stops in the middle of it, the first time; late: its worker is held until the decoder was closed and could not be opened again; time: the pictures are not looked at; none */
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <time.h>
#include <unistd.h>
#include "h264.h"
typedef struct { pthread_mutex_t m; pthread_cond_t c; int on; } event;
void *h264_event(void) { event *e = calloc(1, sizeof *e); pthread_mutex_init(&e->m, 0); pthread_cond_init(&e->c, 0); return e; }
void h264_set(void *p) { event *e = p; pthread_mutex_lock(&e->m); e->on = 1; pthread_cond_signal(&e->c); pthread_mutex_unlock(&e->m); }
int h264_wait(void *p, int ms)
{
  event *e = p; struct timespec t; clock_gettime(CLOCK_REALTIME, &t);
  t.tv_nsec += ms % 1000 * 1000000L; t.tv_sec += ms / 1000 + t.tv_nsec / 1000000000L; t.tv_nsec %= 1000000000L;
  pthread_mutex_lock(&e->m);
  while (!e->on) if (pthread_cond_timedwait(&e->c, &e->m, &t) == ETIMEDOUT) break;
  int on = e->on; e->on = 0; pthread_mutex_unlock(&e->m); return on;
}
void h264_nap(int ms) { usleep(ms * 1000); }
static _Thread_local int is_worker;
static void (*work)(int);

static void *one(void *k) { is_worker = 1; work((int)(long)k); return 0; }
int h264_thread(void (*fn)(int), int k)
{
  pthread_t t; pthread_attr_t a; if (!work) work = fn; pthread_attr_init(&a); pthread_attr_setstacksize(&a, 2 * H264_STACK);
  if (pthread_create(&t, &a, one, (void *)(long)k)) return 0;
  return !pthread_detach(t);            /* the interface has no join: a worker is let go when it stops */
}
void h264_abort(void);
static int stop_at = -1, allocs, blocks;
void *ihu_alloc(size_t n) { if (is_worker && __atomic_fetch_add(&allocs, 1, __ATOMIC_RELAXED) == stop_at) h264_abort(); __atomic_fetch_add(&blocks, 1, __ATOMIC_RELAXED); return calloc(1, n); }
void ihu_free(void *p) { __atomic_fetch_sub(&blocks, 1, __ATOMIC_RELAXED); free(p); }

static int only_time, late_at = -1; static h264_picture held[H264_WORKERS], on;
static unsigned char *kept[H264_WORKERS]; static size_t kept_n; static unsigned next;
int h264_got(const h264_picture *p, unsigned tag, int k)
{
  if (only_time) { h264_hold(p); held[k] = *p; return k; }      /* as view/video.c does it */
  if ((int)(tag >> 2) == __atomic_load_n(&late_at, __ATOMIC_RELAXED)) {
    h264_hold(p); on = *p;
    while (__atomic_load_n(&late_at, __ATOMIC_ACQUIRE) >= 0) h264_nap(1);
  }
  size_t n = (size_t)p->w * p->h * 3 / 2; unsigned char *o = kept[k] = realloc(kept[k], n);
  __atomic_store_n(&kept_n, n, __ATOMIC_RELAXED);
  for (int y = 0; y < p->h; y++, o += p->w) memcpy(o, p->y + y * p->y_row, p->w);
  for (int y = 0; y < p->h / 2; y++) for (int x = 0; x < p->w / 2; x++) { *o++ = p->u[y * p->uv_row + x]; *o++ = p->v[y * p->uv_row + x]; }
  return k;
}
void h264_out(int got, int whole, unsigned tag)
{
  unsigned long long h = 14695981039346656037ull;
  if (tag >> 2 != next++) printf("out of order\n");
  if (only_time) { if (got >= 0) { if (on.of) h264_release(&on); on = held[got]; } return; }
  if (whole > 0) for (size_t i = 0; i + 8 <= __atomic_load_n(&kept_n, __ATOMIC_RELAXED); i += 8) { unsigned long long v; memcpy(&v, kept[got] + i, 8); h = (h ^ v) * 1099511628211ull; h ^= h >> 29; }
  if (tag & 2) printf("%u %s %s %016llx\n", tag >> 2, tag & 1 ? "key" : "-", whole > 0 ? "whole" : "broken", h);
}

#include "libavcodec/refstruct.h"
static FFRefStructPool *pool; static int twice;
static void *at_pool(void *me)
{
  for (int i = 0; i < 50000; i++) {
    void **p = ff_refstruct_pool_get(pool), **q = ff_refstruct_pool_get(pool);
    *p = *q = me; sched_yield();
    if (*p != me || *q != me || p == q) __atomic_store_n(&twice, 1, __ATOMIC_RELAXED);      /* somebody else has got it too */
    ff_refstruct_unref(&p); ff_refstruct_unref(&q);
  }
  return 0;
}
static int pools(void)
{
  pthread_t t[4]; pool = ff_refstruct_pool_alloc(64, 0);
  for (int i = 0; i < 4; i++) pthread_create(&t[i], 0, at_pool, &t[i]);
  for (int i = 0; i < 4; i++) pthread_join(t[i], 0);
  ff_refstruct_pool_uninit(&pool);
  printf("%s, %u bytes left\n", twice ? "one table for two" : "each its own", h264_used); return twice || h264_used;
}

static int ms(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (int)(t.tv_sec * 1000 + t.tv_nsec / 1000000); }
static void look_at_held(void) { static volatile unsigned sum; for (int i = 0; i < on.y_row * on.h; i++) sum += on.y[i]; }

int main(int n, char **a)
{
  if (!strcmp(a[1], "pool")) return pools();
  static unsigned char d[64 << 20]; FILE *f = fopen(a[1], "rb"); int size = (int)fread(d, 1, sizeof d - 64, f), at = atoi(a[4]), settings = 0;
  int cut = !strcmp(a[3], "cut"), gone = !strcmp(a[3], "gone"), alone = !strcmp(a[3], "alone");
  if (!strcmp(a[3], "stop")) stop_at = at * 9;
  only_time = !strcmp(a[3], "time");
  int late = !strcmp(a[3], "late"), count = atoi(a[2]);
  if (late) late_at = at;
  for (int turn = 0; turn < 2; turn++) {                /* closed in the middle and opened again */
    for (int began = ms(); !h264_open(count); h264_nap(1)) if (!late || !turn || ms() - began > 20000) return 2;
    if (late && turn) { look_at_held(); h264_release(&on); }
    next = 0;
    int from = 0, picture = 0, slice = 0, key = 0;
    unsigned tag = 0;
    printf("turn %d\n", turn);
    for (int i = 0; i <= size; i++) {
      int end = i == size, start = !end && i + 3 < size && !d[i] && !d[i + 1] && d[i + 2] == 1;
      if (!end && !start) continue;
      if (slice) {                                      /* a picture ends where the next NAL unit begins */
        int len = i - from;
        int it = picture++ == at;
        if (cut && it) len = len * 2 / 3;
        if (alone && it) h264_give(d, settings, tag++ << 2);
        if (gone && it) { from = i; slice = 0; if (start && (d[i + 3] & 31) == 1) slice = 1, key = 0; continue; }
        unsigned char *copy = calloc(1, len + 64); memcpy(copy, d + from, len);
        int ok = h264_give(copy, len, tag++ << 2 | 2 | key); free(copy);
        if (!ok) { printf("dead\n"); break; }
        from = i; slice = 0;
        if (late && !turn && picture == at + count) break;      /* every worker has one, and the next would wait for the one that is held */
      }
      if (start && ((d[i + 3] & 31) == 5 || (d[i + 3] & 31) == 1)) { slice = 1; key = (d[i + 3] & 31) == 5; if (!settings) settings = i; }
    }
    int closed = h264_close();
    if (late && !turn) {
      int began = ms(), opened = h264_open(count);
      printf("held: closed %d, opened %d, %s\n", closed, opened, ms() - began < 1000 ? "at once" : "after a wait");
      __atomic_store_n(&late_at, -1, __ATOMIC_RELEASE);
      continue;
    }
    if (!closed) return 3;
    if (h264_used || __atomic_load_n(&blocks, __ATOMIC_RELAXED) != !!on.of) return 4;
    if (on.of) look_at_held();      /* still on the screen when there is no decoder any more */
  }
  printf("most memory %u\n", h264_most);
  return 0;
}
