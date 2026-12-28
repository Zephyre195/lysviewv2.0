/* pthread.h for the decoder on the unit: only what FFmpeg's libavutil/thread.h needs. The mutex is the one of h264.c; it guards the pools in
 * refstruct.c, which the workers share. Without it (HAVE_PTHREADS 0) FFmpeg takes no lock there, and two pictures could get the same tables. */
#ifndef IHU_H264_PTHREAD_H
#define IHU_H264_PTHREAD_H
typedef volatile int pthread_mutex_t;
typedef char pthread_once_t;
#define PTHREAD_MUTEX_INITIALIZER 0
#define PTHREAD_ONCE_INIT 0
void h264_lock(volatile int *l);
void h264_unlock(volatile int *l);
static inline int pthread_mutex_init(pthread_mutex_t *m, const void *attr) { (void)attr; *m = 0; return 0; }
static inline int pthread_mutex_lock(pthread_mutex_t *m) { h264_lock(m); return 0; }
static inline int pthread_mutex_unlock(pthread_mutex_t *m) { h264_unlock(m); return 0; }
static inline int pthread_mutex_destroy(pthread_mutex_t *m) { (void)m; return 0; }
/* the decoders are opened one after the other, on one thread */
static inline int pthread_once(pthread_once_t *done, void (*fn)(void)) { if (!*done) { fn(); *done = 1; } return 0; }
#endif
