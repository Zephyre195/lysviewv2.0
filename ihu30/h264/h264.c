/* h264.c - the layer under FFmpeg's H.264 decoder (auto/third_party/ffmpeg): what the decoder calls from libavutil and libavcodec, the
 * frame threads, the pictures, and the functions of h264.h. Each worker decodes a picture of its own, as FFmpeg's frame threads do:
 * picture n goes to worker n % workers. Before it decodes, a worker takes on the state the decoder has after the headers of picture
 * n - 1 (ff_h264_update_thread_context), and the rows of a reference picture it needs are waited for with ff_thread_await_progress.
 * Pictures leave one at a time and in order: h264_out is called for picture n only after picture n - 1. */
#include <stdint.h>
#include <string.h>
#include "h264.h"
#include "libavcodec/avcodec.h"
#include "libavcodec/codec_internal.h"
#include "libavcodec/h264_sei.h"
#include "libavcodec/h264dec.h"
#include "libavcodec/h2645_sei.h"
#include "libavcodec/h274.h"
#include "libavcodec/internal.h"
#include "libavcodec/threadframe.h"
#include "libavutil/buffer.h"
#include "libavutil/cpu.h"
#include "libavutil/dict.h"
#include "libavutil/error.h"
#include "libavutil/frame.h"
#include "libavutil/imgutils.h"
#include "libavutil/pixdesc.h"
#include "libavutil/rational.h"
#include "libavutil/timecode.h"
#include "libavutil/video_enc_params.h"

extern const FFCodec ff_h264_decoder;

/* an abort comes back to a worker's jump point: arm.S provides the pair on the device, libc's on the PC */
#if defined(__arm__)
int h264_setjmp(void *buf);
void h264_longjmp(void *buf) __attribute__((noreturn));
typedef void *jump_t[40];      /* r4-r11, sp, lr and d8-d15: 26 words, with room to spare */
#define SET_JUMP(b) h264_setjmp(b)
#define GO_BACK(b) h264_longjmp(b)
#else
#include <setjmp.h>
typedef jmp_buf jump_t;
#define SET_JUMP(b) setjmp(b)
#define GO_BACK(b) longjmp(b, 1)
#endif

#define ALIGN 32            /* blocks and picture planes start on this */
#define POOL_MAX 16         /* pictures kept for reuse; when the memory is needed for a new one, they are freed */
#define INT_DONE 0x7fffffff /* progress of a finished picture (FFmpeg reports INT_MAX) */

/* ---- one lock for everything shared here, and one in each of FFmpeg's pools (libc/pthread.h). A lock is held for a few instructions only, so another try soon gets it. If not, its holder was put aside:
 * a nap of 0 lets only threads of the same priority run, so after some tries it is a real one, or a holder of lower priority would wait for ever ---- */
static volatile int lk;
void h264_lock(volatile int *l) { for (int n = 0; __sync_lock_test_and_set(l, 1); n++) h264_nap(n > 50); }
void h264_unlock(volatile int *l) { __sync_lock_release(l); }
static void lock(void) { h264_lock(&lk); }
static void unlock(void) { h264_unlock(&lk); }

/* ---- memory. Each block has its header right before its data, and every byte given out counts in h264_used until the block is
 * released. The count is taken before the allocation, so h264_used never goes past H264_ROOM. Every block is on one list, so close
 * can free what a worker left behind when it was aborted. ---- */
enum { PLAIN, BUFFER };
typedef struct block { struct block *next, *prev; void *raw; size_t n; int kind; } block;
static block live = { &live, &live, 0, 0, PLAIN };
unsigned h264_used, h264_most;

static void *grab(size_t n, int kind)
{
  lock();
  if (n > H264_ROOM - h264_used) { unlock(); return 0; }
  h264_used += (unsigned)n;
  if (h264_used > h264_most) h264_most = h264_used;
  unlock();
  uint8_t *raw = ihu_alloc(n + sizeof(block) + ALIGN);
  if (!raw) { lock(); h264_used -= (unsigned)n; unlock(); return 0; }
  block *b = (block *)(((uintptr_t)raw + sizeof(block) + ALIGN - 1) & ~(uintptr_t)(ALIGN - 1)) - 1;
  b->raw = raw; b->n = n; b->kind = kind;
  lock();
  b->next = live.next; b->prev = &live; live.next->prev = b; live.next = b;
  unlock();
  return b + 1;
}

/* takes a block off the list and out of the count; the lock is held */
static void unlink_locked(block *b)
{
  b->prev->next = b->next; b->next->prev = b->prev;
  h264_used -= (unsigned)b->n;
}

static void release(void *data)
{
  block *b = (block *)data - 1;
  lock(); unlink_locked(b); unlock();
  ihu_free(b->raw);
}

static size_t size_of(const void *data) { return ((const block *)data - 1)->n; }

/* ihu_alloc gives zeroed memory, so the mallocz functions need no more than the others */
void *av_malloc(size_t n) { return grab(n, PLAIN); }
void *av_mallocz(size_t n) { return grab(n, PLAIN); }
void *av_malloc_array(size_t nmemb, size_t size) { return size && nmemb > H264_ROOM / size ? 0 : grab(nmemb * size, PLAIN); }
void *av_calloc(size_t nmemb, size_t size) { return av_malloc_array(nmemb, size); }
void av_free(void *p) { if (p) release(p); }
void av_freep(void *pp) { void **p = pp; av_free(*p); *p = 0; }

/* adapted from libavutil/mem.c (LGPL 2.1 or later): on failure the old block is freed too */
void *av_realloc_f(void *p, size_t nelem, size_t elsize)
{
  size_t n = nelem * elsize;
  void *q = nelem && elsize > H264_ROOM / nelem ? 0 : grab(n, PLAIN);
  if (q && p) memcpy(q, p, size_of(p) < n ? size_of(p) : n);
  if (p) av_free(p);
  return q;
}

int av_reallocp_array(void *ptr, size_t nmemb, size_t size)
{
  void **p = ptr;
  *p = av_realloc_f(*p, nmemb, size);
  return *p ? 0 : AVERROR(ENOMEM);
}

void av_fast_malloc(void *ptr, unsigned int *size, size_t min_size)
{
  void **p = ptr;
  if (*size >= min_size && *p) return;
  av_free(*p);
  *p = av_malloc(min_size);
  *size = *p ? (unsigned)min_size : 0;
}

void av_fast_mallocz(void *ptr, unsigned int *size, size_t min_size)
{
  void **p = ptr;
  if (*size >= min_size && *p) return;
  av_free(*p);
  *p = av_mallocz(min_size);
  *size = *p ? (unsigned)min_size : 0;
}

/* as libavutil's: on failure the old block is kept, so the caller's pointer stays valid */
void *av_fast_realloc(void *ptr, unsigned int *size, size_t min_size)
{
  if (*size >= min_size && ptr) return ptr;
  void *q = grab(min_size, PLAIN);
  if (!q) { *size = 0; return 0; }
  if (ptr) { memcpy(q, ptr, size_of(ptr) < min_size ? size_of(ptr) : min_size); av_free(ptr); }
  *size = (unsigned)min_size;
  return q;
}

/* adapted from libavutil/mem.c (LGPL 2.1 or later): an LZ-style copy that may overlap */
void av_memcpy_backptr(uint8_t *dst, int back, int cnt)
{
  while (cnt-- > 0) { *dst = dst[-back]; dst++; }
}

/* ---- pictures. A picture's planes live in an AVBuffer, which AVBufferRef points to. The decoder holds references to it (refs); the
 * program holds it with h264_hold (held), and so does the worker while it decodes the picture (pinned). A buffer is freed, or kept
 * for reuse, when it has no reference and no hold left. ---- */
struct ThreadFrameProgress { int row[2]; };   /* per field: the rows finished, INT_DONE when the picture is finished */
struct AVBuffer {
  uint8_t *data; size_t size;
  unsigned refs, held;
  int orphan, ext, tag;                       /* orphan: closed while held; ext: the data is not ours; tag: the picture's tag */
  void (*free_cb)(void *opaque, uint8_t *data);
  void *opaque;
  struct ThreadFrameProgress prog;
};
static AVBuffer *spare[POOL_MAX];
static int spares;

static AVBuffer *make_buffer(size_t size, int ext)
{
  AVBuffer *b = grab(sizeof *b + (ext ? 0 : ALIGN + size), BUFFER);
  if (!b) return 0;
  b->size = size; b->ext = ext;
  if (!ext) b->data = (uint8_t *)(((uintptr_t)(b + 1) + ALIGN - 1) & ~(uintptr_t)(ALIGN - 1));
  return b;
}

static AVBuffer *take_spare(size_t size)
{
  AVBuffer *b = 0;
  lock();
  for (int i = 0; i < spares && !b; i++)
    if (spare[i]->size == size) { b = spare[i]; spare[i] = spare[--spares]; }
  unlock();
  return b;
}

static void flush_spares(void)
{
  for (;;) {
    lock();
    AVBuffer *b = spares ? spare[--spares] : 0;
    unlock();
    if (!b) return;
    release(b);
  }
}

/* the buffer has no reference and no hold: it goes back to the pool, or is freed. Called with the lock held, which is let go here.
 * The decision and the unlink are under one lock, so a close that comes now finds the block gone and frees nothing twice. */
static void drop_locked(AVBuffer *b)
{
  if (!b->ext && !b->orphan && spares < POOL_MAX) { spare[spares++] = b; unlock(); return; }
  block *h = (block *)b - 1;
  void *raw = h->raw;
  unlink_locked(h);
  unlock();
  if (b->ext && b->free_cb) b->free_cb(b->opaque, b->data);
  ihu_free(raw);
}

static void drop(AVBuffer *b) { lock(); drop_locked(b); }

static void hold(AVBuffer *b) { lock(); b->held++; unlock(); }

static void unhold(AVBuffer *b)
{
  lock();
  if (--b->held == 0 && (b->refs == 0 || b->orphan)) drop_locked(b);
  else unlock();
}

static AVBufferRef *wrap(AVBuffer *b, uint8_t *data, size_t size)
{
  AVBufferRef *r = grab(sizeof *r, PLAIN);
  if (!r) return 0;
  r->buffer = b; r->data = data; r->size = size;
  lock(); b->refs++; unlock();
  return r;
}

AVBufferRef *av_buffer_create(uint8_t *data, size_t size, void (*free_cb)(void *opaque, uint8_t *data), void *opaque, int flags)
{
  (void)flags;
  AVBuffer *b = make_buffer(0, 1);
  if (!b) return 0;
  b->data = data; b->size = size; b->free_cb = free_cb; b->opaque = opaque;
  AVBufferRef *r = wrap(b, data, size);
  if (!r) drop(b);
  return r;
}

AVBufferRef *av_buffer_ref(const AVBufferRef *src) { return wrap(src->buffer, src->data, src->size); }

void av_buffer_unref(AVBufferRef **pr)
{
  AVBufferRef *r = *pr;
  if (!r) return;
  *pr = 0;
  AVBuffer *b = r->buffer;
  release(r);
  lock();
  if (--b->refs == 0 && b->held == 0) drop_locked(b);
  else unlock();
}

int av_buffer_get_ref_count(const AVBufferRef *r) { lock(); int n = (int)r->buffer->refs; unlock(); return n; }
int av_buffer_is_writable(const AVBufferRef *r) { lock(); int w = r->buffer->refs == 1; unlock(); return w; }

/* ---- frames ---- */
AVFrame *av_frame_alloc(void) { return grab(sizeof(AVFrame), PLAIN); }

void av_frame_unref(AVFrame *f)
{
  for (int i = 0; i < AV_NUM_DATA_POINTERS; i++) av_buffer_unref(&f->buf[i]);
  memset(f, 0, sizeof *f);
}

void av_frame_free(AVFrame **pf)
{
  AVFrame *f = *pf;
  if (!f) return;
  av_frame_unref(f);
  release(f);
  *pf = 0;
}

/* the fields that describe a picture but not its samples; the same set as libavutil/frame.c's av_frame_copy_props */
int av_frame_copy_props(AVFrame *dst, const AVFrame *src)
{
  dst->pts = src->pts;
  dst->pkt_dts = src->pkt_dts;
  dst->best_effort_timestamp = src->best_effort_timestamp;
  dst->sample_aspect_ratio = src->sample_aspect_ratio;
  dst->crop_left = src->crop_left; dst->crop_right = src->crop_right;
  dst->crop_top = src->crop_top; dst->crop_bottom = src->crop_bottom;
  dst->color_range = src->color_range;
  dst->color_primaries = src->color_primaries;
  dst->color_trc = src->color_trc;
  dst->colorspace = src->colorspace;
  dst->chroma_location = src->chroma_location;
  dst->pict_type = src->pict_type;
  dst->flags = src->flags;
  dst->repeat_pict = src->repeat_pict;
  return 0;
}

int av_frame_ref(AVFrame *dst, const AVFrame *src)
{
  av_frame_unref(dst);
  av_frame_copy_props(dst, src);
  dst->width = src->width; dst->height = src->height; dst->format = src->format;
  for (int i = 0; i < AV_NUM_DATA_POINTERS; i++) { dst->data[i] = src->data[i]; dst->linesize[i] = src->linesize[i]; }
  dst->extended_data = dst->data;
  if (src->buf[0]) {
    dst->buf[0] = av_buffer_ref(src->buf[0]);
    if (!dst->buf[0]) { av_frame_unref(dst); return AVERROR(ENOMEM); }
  }
  return 0;
}

/* only the 8-bit 4:2:0 layout is used here, so only that is copied */
void av_image_copy(uint8_t *const dst_data[4], const int dst_linesizes[4], const uint8_t *const src_data[4],
                   const int src_linesizes[4], enum AVPixelFormat pix_fmt, int width, int height)
{
  if (pix_fmt != AV_PIX_FMT_YUV420P && pix_fmt != AV_PIX_FMT_YUVJ420P) return;
  for (int p = 0; p < 3; p++) {
    int w = p ? (width + 1) >> 1 : width, h = p ? (height + 1) >> 1 : height;
    for (int y = 0; y < h; y++) memcpy(dst_data[p] + y * dst_linesizes[p], src_data[p] + y * src_linesizes[p], w);
  }
}

int av_frame_copy(AVFrame *dst, const AVFrame *src)
{
  if (dst->width != src->width || dst->height != src->height || dst->format != src->format) return AVERROR(EINVAL);
  av_image_copy(dst->data, dst->linesize, (const uint8_t **)src->data, src->linesize, dst->format, dst->width, dst->height);
  return 0;
}

/* the decoder attaches no side data: SEI messages are not decoded, so there is none to read or remove */
AVFrameSideData *av_frame_get_side_data(const AVFrame *f, enum AVFrameSideDataType type) { (void)f; (void)type; return 0; }
void av_frame_remove_side_data(AVFrame *f, enum AVFrameSideDataType type) { (void)f; (void)type; }
void av_frame_side_data_free(AVFrameSideData ***sd, int *nb_sd) { (void)sd; (void)nb_sd; }

/* ---- pixel formats: only 8-bit 4:2:0 planar, which is what the output is ---- */
static const AVPixFmtDescriptor yuv420p_desc = {
  .name = "yuv420p", .nb_components = 3, .log2_chroma_w = 1, .log2_chroma_h = 1,
  .comp = { { .plane = 0, .step = 1, .offset = 0, .shift = 0, .depth = 8 },
            { .plane = 1, .step = 1, .offset = 0, .shift = 0, .depth = 8 },
            { .plane = 2, .step = 1, .offset = 0, .shift = 0, .depth = 8 } },
};

static int is_420(enum AVPixelFormat f) { return f == AV_PIX_FMT_YUV420P || f == AV_PIX_FMT_YUVJ420P; }

const AVPixFmtDescriptor *av_pix_fmt_desc_get(enum AVPixelFormat pix_fmt) { return is_420(pix_fmt) ? &yuv420p_desc : 0; }
const char *av_get_pix_fmt_name(enum AVPixelFormat pix_fmt) { return is_420(pix_fmt) ? "yuv420p" : "unknown"; }

int av_pix_fmt_get_chroma_sub_sample(enum AVPixelFormat pix_fmt, int *h_shift, int *v_shift)
{
  *h_shift = *v_shift = is_420(pix_fmt) ? 1 : 0;
  return is_420(pix_fmt) ? 0 : AVERROR(EINVAL);
}

int ff_get_format(AVCodecContext *avctx, const enum AVPixelFormat *fmt)
{
  (void)avctx;
  for (; *fmt != AV_PIX_FMT_NONE; fmt++) if (is_420(*fmt)) return *fmt;
  return AVERROR(EINVAL);
}

int av_image_check_size(unsigned int w, unsigned int h, int log_offset, void *log_ctx)
{
  (void)log_offset; (void)log_ctx;
  return w == 0 || h == 0 || w >= 16384 || h >= 16384 ? AVERROR(EINVAL) : 0;
}

/* adapted from libavutil/rational.c (LGPL 2.1 or later): the closest fraction whose parts are at most max. The device divides in 32
 * bits only, so the divisions here are 32-bit, and the products are 64-bit. The numbers are the SPS's aspect ratio, which fits; any
 * that do not give 0/1. */
static uint32_t gcd32(uint32_t a, uint32_t b)
{
  while (b) { uint32_t t = a % b; a = b; b = t; }
  return a;
}

int av_reduce(int *dst_num, int *dst_den, int64_t num, int64_t den, int64_t max)
{
  int sign = (num < 0) ^ (den < 0);
  uint64_t n = num < 0 ? (uint64_t)-num : (uint64_t)num, d = den < 0 ? (uint64_t)-den : (uint64_t)den;
  if (n > UINT32_MAX || d > UINT32_MAX) { *dst_num = 0; *dst_den = 1; return 0; }
  uint32_t n32 = (uint32_t)n, d32 = (uint32_t)d;
  int64_t m = max < 0 ? 0 : max > 0x7fffffff ? 0x7fffffff : max;
  uint32_t g = gcd32(n32, d32);
  if (g) { n32 /= g; d32 /= g; }
  int64_t a0n = 0, a0d = 1, a1n = 1, a1d = 0;
  if (n32 <= m && d32 <= m) { a1n = n32; a1d = d32; d32 = 0; }
  while (d32) {
    uint32_t x = n32 / d32;
    uint32_t next = n32 - d32 * x;
    int64_t a2n = (int64_t)x * a1n + a0n, a2d = (int64_t)x * a1d + a0d;
    if (a2n > m || a2d > m) {
      if (a1n) x = (uint32_t)(m - a0n) / (uint32_t)a1n;
      if (a1d && x > (uint32_t)(m - a0d) / (uint32_t)a1d) x = (uint32_t)(m - a0d) / (uint32_t)a1d;
      if ((uint64_t)d32 * (2 * (uint64_t)x * (uint64_t)a1d + (uint64_t)a0d) > (uint64_t)n32 * (uint64_t)a1d) {
        a1n = (int64_t)x * a1n + a0n;
        a1d = (int64_t)x * a1d + a0d;
      }
      break;
    }
    a0n = a1n; a0d = a1d; a1n = a2n; a1d = a2d;
    n32 = d32; d32 = next;
  }
  *dst_num = sign ? -(int)a1n : (int)a1n;
  *dst_den = (int)a1d;
  return d32 == 0;
}

#if defined(__arm__)
/* the device is a Cortex-A9 with NEON, and the build is for it (build.py: -mfpu=neon), so its flags are fixed */
int av_get_cpu_flags(void) { return AV_CPU_FLAG_ARMV5TE | AV_CPU_FLAG_ARMV6 | AV_CPU_FLAG_VFP | AV_CPU_FLAG_VFPV3 | AV_CPU_FLAG_NEON; }
#endif

/* ---- log and text: the decoder's messages are not shown, so these keep nothing ---- */
void av_log(void *avcl, int level, const char *fmt, ...) { (void)avcl; (void)level; (void)fmt; }
void av_log_once(void *avcl, int initial_level, int subsequent_level, int *state, const char *fmt, ...)
{ (void)avcl; (void)initial_level; (void)subsequent_level; (void)state; (void)fmt; }
void avpriv_report_missing_feature(void *avc, const char *msg, ...) { (void)avc; (void)msg; }
void avpriv_request_sample(void *avc, const char *msg, ...) { (void)avc; (void)msg; }

int av_strerror(int errnum, char *buf, size_t buf_size)
{
  static const char text[] = "error";
  (void)errnum;
  if (buf_size) { size_t i = 0; while (text[i] && i + 1 < buf_size) { buf[i] = text[i]; i++; } buf[i] = 0; }
  return 0;
}

const char *av_default_item_name(void *ctx) { (void)ctx; return "h264"; }
const char *av_color_primaries_name(enum AVColorPrimaries p) { (void)p; return "unknown"; }
const char *av_color_transfer_name(enum AVColorTransferCharacteristic t) { (void)t; return "unknown"; }
const char *av_color_space_name(enum AVColorSpace s) { (void)s; return "unknown"; }

char av_get_picture_type_char(enum AVPictureType t)
{
  static const char c[] = "?IPBSipb";   /* AV_PICTURE_TYPE_NONE, I, P, B, S, SI, SP, BI */
  return t >= 0 && t <= AV_PICTURE_TYPE_BI ? c[t] : '?';
}

/* the metadata dictionary is not kept: nothing reads it */
int av_dict_set(AVDictionary **pm, const char *key, const char *value, int flags)
{
  (void)pm; (void)key; (void)value; (void)flags;
  return 0;
}

/* timecodes come from SEI messages, which are not decoded */
uint32_t av_timecode_get_smpte(AVRational rate, int drop, int hh, int mm, int ss, int ff)
{ (void)rate; (void)drop; (void)hh; (void)mm; (void)ss; (void)ff; return 0; }
char *av_timecode_make_smpte_tc_string2(char *buf, AVRational rate, uint32_t tcsmpte, int prevent_df, int skip_field)
{ (void)rate; (void)tcsmpte; (void)prevent_df; (void)skip_field; buf[0] = 0; return buf; }

uint8_t *av_packet_get_side_data(const AVPacket *pkt, enum AVPacketSideDataType type, size_t *size)
{ (void)pkt; (void)type; if (size) *size = 0; return 0; }

AVFrameSideData *ff_frame_new_side_data(const AVCodecContext *avctx, AVFrame *frame, enum AVFrameSideDataType type, size_t size, AVDictionary **options)
{ (void)avctx; (void)frame; (void)type; (void)size; (void)options; return 0; }
AVFrameSideData *ff_frame_new_side_data_from_buf(const AVCodecContext *avctx, AVFrame *frame, enum AVFrameSideDataType type, AVBufferRef **buf)
{ (void)avctx; (void)frame; (void)type; (void)buf; return 0; }

AVVideoEncParams *av_video_enc_params_create_side_data(AVFrame *frame, enum AVVideoEncParamsType type, unsigned int nb_blocks)
{ (void)frame; (void)type; (void)nb_blocks; return 0; }

/* ---- what the decoder asks of the SEI parser, the film grain and the hardware. None of these is used: the SEI messages (recovery
 * points, picture timing, frame packing) are skipped, so a stream must start with an IDR picture. ---- */
int ff_h264_sei_decode(H264SEIContext *h, GetBitContext *gb, const H264ParamSets *ps, void *logctx)
{ (void)h; (void)gb; (void)ps; (void)logctx; return 0; }
void ff_h264_sei_uninit(H264SEIContext *h) { (void)h; }
const char *ff_h264_sei_stereo_mode(const H2645SEIFramePacking *h) { (void)h; return 0; }
int ff_h264_sei_process_picture_timing(H264SEIPictureTiming *h, const SPS *sps, void *logctx)
{ (void)h; (void)sps; (void)logctx; return 0; }
int ff_h2645_sei_ctx_replace(H2645SEI *dst, const H2645SEI *src) { (void)dst; (void)src; return 0; }
int ff_h2645_sei_to_frame(AVFrame *frame, H2645SEI *sei, enum AVCodecID codec_id, AVCodecContext *avctx, const H2645VUI *vui,
                          unsigned bit_depth_luma, unsigned bit_depth_chroma, int seed)
{ (void)frame; (void)sei; (void)codec_id; (void)avctx; (void)vui; (void)bit_depth_luma; (void)bit_depth_chroma; (void)seed; return 0; }
int ff_h274_apply_film_grain(AVFrame *out, const AVFrame *in, H274FilmGrainDatabase *db, const AVFilmGrainParams *params)
{ (void)out; (void)in; (void)db; (void)params; return AVERROR(ENOSYS); }
int ff_hwaccel_frame_priv_alloc(AVCodecContext *avctx, void **priv) { (void)avctx; *priv = 0; return 0; }
int ff_set_sar(AVCodecContext *avctx, AVRational sar) { avctx->sample_aspect_ratio = sar; return 0; }

/* ---- the workers. Each has its own decoder, its own events (each awaited by that worker alone, except slot, which h264_give awaits),
 * and the picture it has in hand. */
enum { EV_JOB, EV_SETUP, EV_TURN, EV_PROG, EV_SLOT, EVS };
typedef struct worker {
  int k;
  AVCodecContext *ctx;                 /* the decoder; 0 when it is not open */
  AVFrame *frame;                      /* the decoder's output */
  uintptr_t top;                       /* a local's address at the top of the worker's stack; 0 when it has none */
  jump_t jump;                         /* an abort comes back here */
  void *ev[EVS];
  int waiting;                         /* 1: waiting for rows of another picture (under lock) */
  uint8_t *in; int in_n; size_t in_cap; /* the picture in hand: its NAL units, padded; the buffer's size */
  unsigned tag;                        /* the program's tag for it */
  int no;                              /* its number since the decoder was opened */
  int picture;                         /* 1: it has slices; 0: settings only */
  int pics;                            /* pictures the decoder made for it: more than one means a gap in frame_num came before it */
  int job, idle;                       /* job: given and not yet decoded; idle: nothing in hand */
  int setup;                           /* the number of the last picture whose headers are set up */
  AVBuffer *pinned;                    /* the picture being decoded, held until its rows are finished */
  int value, whole;                    /* what h264_out gets */
} worker;
static worker ws[H264_WORKERS];
static int made;                       /* the events exist */
static int workers, started, given, out_next, dead, hung;   /* started: the worker threads that exist; they stay for the program's life */
static int dead_now(void) { lock(); int d = dead; unlock(); return d; }

/* the worker whose stack holds this address: an abort and a wait need it to know which picture they belong to */
static worker *self(void)
{
  int here = 0;
  uintptr_t a = (uintptr_t)&here;
  worker *found = 0;
  lock();
  for (int k = 0; k < workers; k++) {
    worker *w = &ws[k];
    if (w->top && a <= w->top && w->top - a < H264_STACK) found = w;   /* the stack below the top: a neighbour's stack is not this one */
  }
  unlock();
  return found;
}

/* every worker that waits for rows is woken */
static void wake(void)
{
  for (int k = 0; k < workers; k++) {
    lock(); int waiting = ws[k].waiting; unlock();
    if (waiting) h264_set(ws[k].ev[EV_PROG]);
  }
}

/* the picture's headers are set up: the next worker may take on its state */
static void mark_setup(worker *w, int no)
{
  lock(); w->setup = no; unlock();
  h264_set(ws[(w->k + 1) % workers].ev[EV_SETUP]);
}

/* the job's picture is finished: its rows are all done, and the job's hold on it ends */
static void unpin(worker *w)
{
  AVBuffer *b = w->pinned;
  if (!b) return;
  w->pinned = 0;
  lock(); b->prog.row[0] = b->prog.row[1] = INT_DONE; unlock();
  wake();
  unhold(b);
}

/* the picture is taken by this worker: it is held until the job ends */
static void pin(worker *w, AVBuffer *b)
{
  unpin(w);
  hold(b);
  w->pinned = b;
}

/* the decoder's own frame threads copy these from the context of the picture before (update_context_from_thread, in
 * libavcodec/pthread_frame.c, LGPL 2.1 or later), along with the state ff_h264_update_thread_context copies */
static void copy_fields(AVCodecContext *dst, const AVCodecContext *src)
{
  dst->width = src->width; dst->height = src->height;
  dst->coded_width = src->coded_width; dst->coded_height = src->coded_height;
  dst->pix_fmt = src->pix_fmt; dst->sw_pix_fmt = src->sw_pix_fmt;
  dst->has_b_frames = src->has_b_frames;
  dst->sample_aspect_ratio = src->sample_aspect_ratio;
  dst->profile = src->profile; dst->level = src->level;
  dst->bits_per_raw_sample = src->bits_per_raw_sample;
  dst->color_primaries = src->color_primaries; dst->color_trc = src->color_trc;
  dst->colorspace = src->colorspace; dst->color_range = src->color_range;
  dst->chroma_sample_location = src->chroma_sample_location;
}

/* the picture's planes: the decoder writes whole macroblocks, so the buffer is the coded size, with rows 64 bytes apart */
static int frame_data(AVCodecContext *avctx, AVFrame *f, AVBuffer **out)
{
  int w = avctx->coded_width, h = avctx->coded_height;
  if (w <= 0 || h <= 0 || w > H264_WIDEST || h > H264_HIGHEST) return AVERROR(EINVAL);
  int ls0 = (w + 63) & ~63, ls1 = ls0 / 2;
  size_t uv = (size_t)ls1 * (h / 2), size = (size_t)ls0 * h + 2 * uv;
  AVBuffer *b = take_spare(size);
  if (!b) {
    b = make_buffer(size, 0);
    if (!b) { flush_spares(); b = make_buffer(size, 0); }   /* the pictures kept for reuse may be what is in the way */
    if (!b) return AVERROR(ENOMEM);
  }
  worker *me = avctx->opaque;
  b->tag = me ? (int)me->tag : 0;
  b->prog.row[0] = b->prog.row[1] = -1;
  f->buf[0] = wrap(b, b->data, size);
  if (!f->buf[0]) { drop(b); return AVERROR(ENOMEM); }
  f->data[0] = b->data; f->data[1] = b->data + (size_t)ls0 * h; f->data[2] = f->data[1] + uv;
  f->linesize[0] = ls0; f->linesize[1] = f->linesize[2] = ls1;
  f->extended_data = f->data;
  f->width = w; f->height = h; f->format = AV_PIX_FMT_YUV420P;
  if (me) { me->pics++; pin(me, b); }
  *out = b;
  return 0;
}

/* ---- frame threads, as the decoder uses them (threadframe.h). The progress of a picture lives in its buffer, so it is there for as
 * long as any reference to the picture is. ---- */
int ff_thread_get_ext_buffer(AVCodecContext *avctx, ThreadFrame *f, int flags)
{
  AVBuffer *b;
  (void)flags;
  int r = frame_data(avctx, f->f, &b);
  if (r < 0) return r;
  f->owner[0] = avctx; f->owner[1] = 0;
  f->progress = &b->prog;
  return 0;
}

int ff_thread_get_buffer(AVCodecContext *avctx, AVFrame *f, int flags)
{
  AVBuffer *b;
  (void)flags;
  return frame_data(avctx, f, &b);
}

void ff_thread_release_ext_buffer(ThreadFrame *f)
{
  f->owner[0] = f->owner[1] = 0;
  f->progress = 0;
  if (f->f) av_frame_unref(f->f);
}

int ff_thread_ref_frame(ThreadFrame *dst, const ThreadFrame *src)
{
  dst->owner[0] = src->owner[0]; dst->owner[1] = src->owner[1];
  dst->progress = src->progress;
  return av_frame_ref(dst->f, src->f);
}

int ff_thread_replace_frame(ThreadFrame *dst, const ThreadFrame *src)
{
  if (dst == src) return 0;
  ff_thread_release_ext_buffer(dst);
  return ff_thread_ref_frame(dst, src);
}

void ff_thread_report_progress(ThreadFrame *f, int n, int field)
{
  if (!f->progress) return;
  lock(); if (f->progress->row[field] < n) f->progress->row[field] = n; unlock();
  wake();
}

void ff_thread_await_progress(const ThreadFrame *f, int n, int field)
{
  worker *me = self();
  if (!f->progress || !me) return;
  for (;;) {
    lock();
    int ready = f->progress->row[field] >= n;
    me->waiting = !ready;
    int died = dead;
    unlock();
    if (died) h264_abort();            /* the decoder stopped: an aborted picture's rows are marked done too, so ready is not enough */
    if (ready) return;
    h264_wait(me->ev[EV_PROG], 5);
  }
}

int ff_thread_can_start_frame(AVCodecContext *avctx) { (void)avctx; return 1; }

void ff_thread_finish_setup(AVCodecContext *avctx)
{
  worker *w = avctx->opaque;
  if (w) mark_setup(w, w->no);
}

/* ---- the job: a picture given to a worker. The decoder runs with its own frame state, copied from the picture before, and
 * the pictures leave in order through emit. ---- */
static void wait_setup(worker *me, worker *p, int no)
{
  for (;;) {
    lock(); int ready = p->setup >= no, died = dead; unlock();
    if (died) h264_abort();            /* an aborted worker marks its setup done too: its state must not be copied */
    if (ready) return;
    h264_wait(me->ev[EV_SETUP], 5);
  }
}

/* h264_out for this picture, when it is its turn; then the worker is free again */
static void emit(worker *w)
{
  for (;;) {
    lock(); int turn = out_next == w->no; unlock();
    if (turn) break;
    h264_wait(w->ev[EV_TURN], 5);
  }
  h264_out(w->value, w->whole, w->tag);
  worker *next = &ws[(w->k + 1) % workers];
  lock(); out_next = w->no + 1; w->job = 0; w->idle = 1; unlock();
  h264_set(next->ev[EV_TURN]);
  h264_set(w->ev[EV_SLOT]);
}

/* what the output of this picture is, from the decoder's answer */
static void pick(worker *w, int r, int got)
{
  w->value = -1; w->whole = -1;
  /* shortcut: a slice that lacks only its last few bytes is not noticed, as in FFmpeg itself (nothing
   * says so when the data ends inside the last macroblocks). If it ever shows, h264_slice.c has to tell */
  if (r < 0) return;
  /* the decoder makes a stand-in picture for each frame_num missing before this one, and this one was decoded against them: broken */
  if (w->pics > 1) return;
  if (!got) { w->whole = w->picture ? -1 : 0; return; }
  AVFrame *f = w->frame;
  AVBuffer *b = f->buf[0] ? f->buf[0]->buffer : 0;
  if (!b || b->tag != (int)w->tag) return;     /* the decoder gave out another picture: not supported (no reordering here) */
  int top = f->crop_top, left = f->crop_left;
  h264_picture p = {
    .y = f->data[0] + top * f->linesize[0] + left,
    .u = f->data[1] + (top / 2) * f->linesize[1] + left / 2,
    .v = f->data[2] + (top / 2) * f->linesize[2] + left / 2,
    .y_row = f->linesize[0], .uv_row = f->linesize[1],
    .w = f->width - left - f->crop_right, .h = f->height - top - f->crop_bottom,
    .of = b,
  };
  w->value = h264_got(&p, w->tag, w->k);
  w->whole = w->value < 0 ? -1 : 1;     /* the program refused the picture: it is broken, and its got is -1 */
  av_frame_unref(f);
}

static void run(worker *w)
{
  int n = w->no, got = 0, r = 0;
  AVCodecContext *c = w->ctx;
  w->pics = 0;
  if (workers > 1 && n > 0) {
    worker *p = &ws[(n - 1) % workers];
    wait_setup(w, p, n - 1);
    copy_fields(c, p->ctx);
    r = ff_h264_update_thread_context(c, p->ctx);
  }
  if (r >= 0 && !dead_now()) {         /* after the decoder stopped, nothing is decoded: the picture is broken */
    AVPacket pkt;
    memset(&pkt, 0, sizeof pkt);
    pkt.data = w->in; pkt.size = w->in_n;
    av_frame_unref(w->frame);
    r = ff_h264_decoder.cb.decode(c, w->frame, &got, &pkt);
  }
  mark_setup(w, n);
  pick(w, r, got);
  unpin(w);
  emit(w);
}

/* an abort in the middle of a picture comes back here: the picture is broken, and the decoder is dead from now on */
static void finish_broken(worker *w)
{
  lock(); dead = 1; w->waiting = 0; unlock();
  av_frame_unref(w->frame);
  unpin(w);
  mark_setup(w, w->no);
  w->value = -1; w->whole = -1;
  emit(w);
}

static void next_job(worker *w)
{
  for (;;) {
    lock(); int job = w->job; unlock();
    if (job) return;
    h264_wait(w->ev[EV_JOB], 1000);    /* h264_give sets the event; the timeout only backs it up */
  }
}

/* the thread never returns: its handle could not be closed, so each open would leak one */
static void work(int k)
{
  worker *w = &ws[k];
  int here = 0;
  lock(); w->top = (uintptr_t)&here; unlock();
  if (SET_JUMP(w->jump)) finish_broken(w);
  for (;;) { next_job(w); run(w); }
}

/* ---- the decoder for one worker: the FFmpeg context, set up the way avcodec_open2 and the frame threads set it up ---- */
static int serial_execute(AVCodecContext *c, int (*func)(AVCodecContext *c2, void *arg), void *arg, int *ret, int count, int size)
{
  for (int i = 0; i < count; i++) {
    int r = func(c, (char *)arg + i * size);
    if (ret) ret[i] = r;
  }
  return 0;
}

static int make_ctx(worker *w, int n)
{
  AVCodecContext *c = av_mallocz(sizeof *c);
  AVCodecInternal *in = av_mallocz(sizeof *in);
  if (!c || !in) return -1;
  c->priv_data = av_mallocz(ff_h264_decoder.priv_data_size);
  if (!c->priv_data) return -1;
  in->is_copy = w->k > 0;                     /* the second worker copies the first, as a frame thread's copies do */
  c->internal = in;
  c->codec = &ff_h264_decoder.p;
  c->codec_id = AV_CODEC_ID_H264;
  c->codec_type = AVMEDIA_TYPE_VIDEO;
  c->thread_count = n;
  c->active_thread_type = n > 1 ? FF_THREAD_FRAME : 0;
  c->err_recognition = AV_EF_EXPLODE;          /* a damaged picture is an error, so it is shown as broken, not as a picture */
  c->execute = serial_execute;
  c->opaque = w;
  c->pix_fmt = AV_PIX_FMT_YUV420P;
  if (ff_h264_decoder.init(c) < 0) return -1;
  w->ctx = c;
  return 0;
}

/* ---- the program's side: open, give, close ---- */
int h264_open(int n)
{
  if (hung && !h264_close()) return 0;
  if (workers || n < 1 || n > H264_WORKERS) return 0;
  if (!made) {
    for (int k = 0; k < H264_WORKERS; k++) for (int e = 0; e < EVS; e++) ws[k].ev[e] = h264_event();
    made = 1;
  }
  lock(); h264_most = h264_used; given = out_next = 0; dead = 0; unlock();
  for (int k = 0; k < H264_WORKERS; k++) { ws[k].job = 0; ws[k].idle = 1; }   /* close waits for idle: a worker this open does not reach must not hold it up */
  for (int k = 0; k < n; k++) {
    worker *w = &ws[k];
    w->k = k; w->ctx = 0; w->frame = 0; w->in = 0; w->in_n = 0; w->in_cap = 0; w->pinned = 0;
    w->setup = -1; w->waiting = 0;
    if (!(w->frame = av_frame_alloc()) || make_ctx(w, n)) { workers = n; h264_close(); return 0; }
  }
  lock(); workers = n; unlock();
  for (; started < n; started++)
    if (!h264_thread(work, started)) { h264_close(); return 0; }
  return 1;
}

int h264_give(const unsigned char *p, int n, unsigned tag)
{
  if (!workers || dead_now() || hung || given == 0x7fffffff) return 0;   /* the picture numbers would overflow: open again */
  worker *w = &ws[given % workers];
  for (;;) {
    lock(); int idle = w->idle; unlock();
    if (idle) break;
    h264_wait(w->ev[EV_SLOT], 5);
  }
  if (w->in_cap < (size_t)n + H264_PADDING) {       /* the buffer is kept for the next picture of this worker */
    av_free(w->in);
    w->in = av_malloc((size_t)n + H264_PADDING);
    w->in_cap = w->in ? (size_t)n + H264_PADDING : 0;
    if (!w->in) return 0;
  }
  memcpy(w->in, p, n);
  memset(w->in + n, 0, H264_PADDING);
  lock();
  w->in_n = n; w->tag = tag; w->no = given; w->picture = (int)(tag >> 1 & 1);
  w->job = 1; w->idle = 0; given++;
  unlock();
  h264_set(w->ev[EV_JOB]);
  return 1;
}

int h264_dead(void) { return dead_now(); }

/* the pictures given are decoded and come out first; then the decoders are closed. A worker that is not done in about 5 s leaves
 * the decoder half closed: everything it may still use stays, and the next open or close looks once more, without waiting. The workers stay, waiting for the next open. */
int h264_close(void)
{
  if (!workers) return 1;
  for (int k = 0; k < workers; k++) {
    worker *w = &ws[k];
    for (int i = 0; ; i++) {
      lock(); int idle = w->idle; unlock();
      if (idle) break;
      if (hung || i > 500) { hung = 1; return 0; }
      h264_wait(w->ev[EV_SLOT], 10);
    }
  }
  hung = 0;
  for (int k = 0; k < workers; k++) {
    worker *w = &ws[k];
    if (w->ctx && !dead) ff_h264_decoder.close(w->ctx);   /* an aborted decoder is left as it is: its state is not consistent */
    w->ctx = 0; w->frame = 0; w->in = 0; w->in_cap = 0;
  }
  /* what is left: every block, except pictures the program still holds. Those are freed when it lets go of them, and from now on they
   * do not count (their size goes to 0 so that release subtracts nothing). */
  lock();
  spares = 0;
  for (block *b = live.next; b != &live; b = b->next)
    if (b->kind == BUFFER && ((AVBuffer *)(b + 1))->held) {
      ((AVBuffer *)(b + 1))->orphan = 1;
      h264_used -= (unsigned)b->n; b->n = 0;
    }
  unlock();
  for (;;) {
    lock();
    block *v = live.next;
    while (v != &live && v->kind == BUFFER && ((AVBuffer *)(v + 1))->held) v = v->next;
    if (v == &live) { unlock(); break; }
    unlink_locked(v);
    unlock();
    if (v->kind == BUFFER && ((AVBuffer *)(v + 1))->ext && ((AVBuffer *)(v + 1))->free_cb)
      ((AVBuffer *)(v + 1))->free_cb(((AVBuffer *)(v + 1))->opaque, ((AVBuffer *)(v + 1))->data);
    ihu_free(v->raw);
  }
  /* an abort inside ihu_alloc leaves its reservation counted, with no block to show it: nothing is left now, so nothing is counted */
  lock(); workers = 0; h264_used = 0; unlock();
  return 1;
}

void h264_hold(const h264_picture *p) { if (p->of) hold(p->of); }

void h264_release(h264_picture *p)
{
  AVBuffer *b = p->of;
  p->of = 0;
  if (b) unhold(b);
}

/* ---- abort: back to the worker's jump point, when it is on a worker. Off the workers nothing can come back, so it stops here. ---- */
void h264_abort(void)
{
  worker *w = self();
  if (!w) for (;;) h264_nap(1000);
  lock(); dead = 1; unlock();
  GO_BACK(w->jump);
}

#if defined(__arm__)
/* the decoder's assertions end here: on the device nothing else is there to stop the program, so it is an abort */
void abort(void) { h264_abort(); }
#endif
