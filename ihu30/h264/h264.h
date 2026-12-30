/* h264.h - the H.264 decoder of Lysview: FFmpeg's, from auto/third_party/ffmpeg, run through the layer in h264.c. Two or three workers
 * decode as many pictures at once. view/video.c is its user. */
#pragma once
#include <stddef.h>
#define H264_ROOM (32u << 20)        /* the most memory there may be at once */
#define H264_WIDEST 1920
#define H264_HIGHEST 1920
#define H264_PADDING 64              /* zero bytes behind the NAL units given */
#define H264_STACK (256 * 1024)      /* stack of each worker */
#define H264_WORKERS 3
#ifdef __cplusplus
extern "C" {
#endif
typedef struct {
  const unsigned char *y, *u, *v;   /* the cropped picture; u and v: 4:2:0, one byte each */
  int y_row, uv_row, w, h;          /* row lengths in bytes; the size of the picture */
  void *of;                         /* for h264_hold; 0 = none */
} h264_picture;
int h264_open(int workers);                              /* 1: ready. 0 also while a worker that close gave up on is still at work */
int h264_give(const unsigned char *p, int n, unsigned tag);   /* the NAL units of one picture; 0: the decoder is dead */
int h264_dead(void);                                     /* it stopped in the middle: close, and open again */
int h264_close(void);                                    /* 0: a worker is not done after about 5 s: open or close finishes it once it is */
void h264_hold(const h264_picture *p);                   /* in h264_got: the picture stays unchanged until h264_release */
void h264_release(h264_picture *p);
extern unsigned h264_used, h264_most;                    /* bytes now, and the most there were */
void h264_abort(void) __attribute__((noreturn));         /* on a worker: leaves the decoder from the middle; it is dead after */

/* the program supplies these */
int h264_got(const h264_picture *p, unsigned tag, int worker);   /* on the worker's thread; its value goes to h264_out */
void h264_out(int got, int whole, unsigned tag);         /* in order, one at a time. whole: 1, 0 = no picture, -1 = broken */
void *h264_event(void);                                  /* an auto-reset event */
void h264_set(void *event);
int h264_wait(void *event, int ms);                      /* 0: timed out */
void h264_nap(int ms);
int h264_thread(void (*fn)(int), int k);                 /* starts worker k with H264_STACK of stack; 0: it could not */
void *ihu_alloc(size_t n);                               /* zeroed */
void ihu_free(void *p);
#ifdef __cplusplus
}
#endif
