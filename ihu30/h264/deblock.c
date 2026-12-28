/* deblock.c - FFmpeg has the filters for the edges of intra blocks only in C on a 32-bit ARM: here they are with NEON.
 * Its own table of functions is filled in first, then these take their places in it. */
#include "config.h"
#if ARCH_ARM
#define ff_h264dsp_init_arm theirs
#include "libavcodec/arm/h264dsp_init_arm.c"
#undef ff_h264dsp_init_arm
#include <arm_neon.h>

typedef uint8x16_t u8q; typedef uint16x8_t u16q;
#define WIDE(op, a, b) { op(vget_low_u8(a), vget_low_u8(b)), op(vget_high_u8(a), vget_high_u8(b)) }
#define NARROW(x, n) vcombine_u8(vrshrn_n_u16(x[0], n), vrshrn_n_u16(x[1], n))
static inline int none(u8q m) { return !vget_lane_u64(vreinterpret_u64_u8(vorr_u8(vget_low_u8(m), vget_high_u8(m))), 0); }

/* a[0..7] = p3 p2 p1 p0 q0 q1 q2 q3. 0: nothing changes */
static av_always_inline int luma(u8q *a, int alpha, int beta)
{
  const u8q p3 = a[0], p2 = a[1], p1 = a[2], p0 = a[3], q0 = a[4], q1 = a[5], q2 = a[6], q3 = a[7], b = vdupq_n_u8(beta), d = vabdq_u8(p0, q0);
  const u8q on = vandq_u8(vcltq_u8(d, vdupq_n_u8(alpha)), vandq_u8(vcltq_u8(vabdq_u8(p1, p0), b), vcltq_u8(vabdq_u8(q1, q0), b)));
  if (none(on)) return 0;
  const u8q strong = vandq_u8(on, vcltq_u8(d, vdupq_n_u8((alpha >> 2) + 2)));
  const u8q sp = vandq_u8(strong, vcltq_u8(vabdq_u8(p2, p0), b)), sq = vandq_u8(strong, vcltq_u8(vabdq_u8(q2, q0), b));
  const u16q mid[2] = WIDE(vaddl_u8, p0, q0), p21[2] = WIDE(vaddl_u8, p2, p1), q21[2] = WIDE(vaddl_u8, q2, q1), p32[2] = WIDE(vaddl_u8, p3, p2), q32[2] = WIDE(vaddl_u8, q3, q2);
  const u16q pq1[2] = WIDE(vaddl_u8, p1, q1), p10[2] = WIDE(vaddl_u8, p1, p0), q10[2] = WIDE(vaddl_u8, q1, q0);
  u16q np0[2], np1[2], np2[2], nq0[2], nq1[2], nq2[2], wp[2], wq[2];
  for (int i = 0; i < 2; i++) {
    np1[i] = vaddq_u16(p21[i], mid[i]); nq1[i] = vaddq_u16(q21[i], mid[i]);
    np2[i] = vaddq_u16(vaddq_u16(p32[i], p32[i]), np1[i]); nq2[i] = vaddq_u16(vaddq_u16(q32[i], q32[i]), nq1[i]);
    np0[i] = vaddq_u16(np1[i], vaddq_u16(mid[i], pq1[i])); nq0[i] = vaddq_u16(nq1[i], vaddq_u16(mid[i], pq1[i]));
    wp[i] = vaddq_u16(p10[i], pq1[i]); wq[i] = vaddq_u16(q10[i], pq1[i]);
  }
  a[1] = vbslq_u8(sp, NARROW(np2, 3), p2); a[6] = vbslq_u8(sq, NARROW(nq2, 3), q2);
  a[2] = vbslq_u8(sp, NARROW(np1, 2), p1); a[5] = vbslq_u8(sq, NARROW(nq1, 2), q1);
  a[3] = vbslq_u8(sp, NARROW(np0, 3), vbslq_u8(on, NARROW(wp, 2), p0));
  a[4] = vbslq_u8(sq, NARROW(nq0, 3), vbslq_u8(on, NARROW(wq, 2), q0));
  return 1;
}

static void turn(u8q *a)                                /* two squares of 8 x 8 at once */
{
  for (int i = 0; i < 8; i += 2) { uint8x16x2_t t = vtrnq_u8(a[i], a[i + 1]); a[i] = t.val[0]; a[i + 1] = t.val[1]; }
  for (int i = 0; i < 8; i++) if (!(i & 2)) { uint16x8x2_t t = vtrnq_u16(vreinterpretq_u16_u8(a[i]), vreinterpretq_u16_u8(a[i + 2])); a[i] = vreinterpretq_u8_u16(t.val[0]); a[i + 2] = vreinterpretq_u8_u16(t.val[1]); }
  for (int i = 0; i < 4; i++) { uint32x4x2_t t = vtrnq_u32(vreinterpretq_u32_u8(a[i]), vreinterpretq_u32_u8(a[i + 4])); a[i] = vreinterpretq_u8_u32(t.val[0]); a[i + 4] = vreinterpretq_u8_u32(t.val[1]); }
}

static void luma_v(uint8_t *p, ptrdiff_t row, int alpha, int beta)
{
  u8q a[8];
  for (int i = 0; i < 8; i++) a[i] = vld1q_u8(p + (i - 4) * row);
  if (luma(a, alpha, beta)) for (int i = 1; i < 7; i++) vst1q_u8(p + (i - 4) * row, a[i]);
}

static void luma_h(uint8_t *p, ptrdiff_t row, int alpha, int beta)
{
  u8q a[8];
  p -= 4;
  for (int i = 0; i < 8; i++) a[i] = vcombine_u8(vld1_u8(p + i * row), vld1_u8(p + (i + 8) * row));
  turn(a);
  if (!luma(a, alpha, beta)) return;
  turn(a);
  for (int i = 0; i < 8; i++) { vst1_u8(p + i * row, vget_low_u8(a[i])); vst1_u8(p + (i + 8) * row, vget_high_u8(a[i])); }
}

static av_always_inline uint8x8x2_t chroma(uint8x8_t p1, uint8x8_t p0, uint8x8_t q0, uint8x8_t q1, int alpha, int beta)
{
  const uint8x8_t b = vdup_n_u8(beta), on = vand_u8(vclt_u8(vabd_u8(p0, q0), vdup_n_u8(alpha)), vand_u8(vclt_u8(vabd_u8(p1, p0), b), vclt_u8(vabd_u8(q1, q0), b)));
  const u16q both = vaddl_u8(p1, q1);
  uint8x8x2_t r = {{vbsl_u8(on, vrshrn_n_u16(vaddq_u16(both, vaddl_u8(p1, p0)), 2), p0), vbsl_u8(on, vrshrn_n_u16(vaddq_u16(both, vaddl_u8(q1, q0)), 2), q0)}};
  return r;
}
static void chroma_v(uint8_t *p, ptrdiff_t row, int alpha, int beta)
{
  uint8x8x2_t r = chroma(vld1_u8(p - 2 * row), vld1_u8(p - row), vld1_u8(p), vld1_u8(p + row), alpha, beta);
  vst1_u8(p - row, r.val[0]); vst1_u8(p, r.val[1]);
}
static void chroma_h(uint8_t *p, ptrdiff_t row, int alpha, int beta)
{
  uint8x8x4_t a = {{vdup_n_u8(0), vdup_n_u8(0), vdup_n_u8(0), vdup_n_u8(0)}};
#define EACH(X) X(0) X(1) X(2) X(3) X(4) X(5) X(6) X(7)
#define IN(i) a = vld4_lane_u8(p - 2 + i * row, a, i);
#define OUT(i) vst2_lane_u8(p - 1 + i * row, r, i);
  EACH(IN)
  uint8x8x2_t r = chroma(a.val[0], a.val[1], a.val[2], a.val[3], alpha, beta);
  EACH(OUT)
}

av_cold void ff_h264dsp_init_arm(H264DSPContext *c, const int bits, const int chroma_kind)
{
  theirs(c, bits, chroma_kind);
  if (bits != 8) return;
  c->h264_v_loop_filter_luma_intra = luma_v;
  c->h264_h_loop_filter_luma_intra = luma_h;
  if (chroma_kind > 1) return;
  c->h264_v_loop_filter_chroma_intra = chroma_v;
  c->h264_h_loop_filter_chroma_intra = chroma_h;
}
#endif
