/* cabac_arm.h - the innermost steps of the decoder, in place of FFmpeg's libavcodec/arm/cabac.h: a bin in 19 instructions, the sign of a
 * level in 12, a bypass bin in 13. Pictures full of detail spend half their time in them. Every refill stops 8 to 9 bytes past the end of
 * the slice's data. FFmpeg's own H.264 CABAC (h264_cabac.c) reads on without a limit and looks after each macroblock whether it is more than
 * 4 bytes past the end, which is how a cut slice is noticed: so it has to get that far. But a damaged macroblock can read kilobytes, and the
 * padding is 64 bytes. The residual's copy of the
 * stream has no end (h264_cabac.c does not copy it), so the significance hook gives it the slice's end before any bin of the block.
 * After FFmpeg's get_cabac_inline_arm and get_cabac_bypass_sign (LGPL 2.1 or later), and the significance loops of h264_cabac.c. */
#pragma once
#define AVCODEC_ARM_CABAC_H                            /* theirs is left out */
#include <stddef.h>
#include "libavutil/attributes.h"
#include "libavcodec/cabac.h"
extern const uint8_t ff_h264_cabac_tables[512 + 4 * 2 * 64 + 4 * 64 + 63];

#define get_cabac_inline get_cabac_inline_arm
static av_always_inline int get_cabac_inline_arm(CABACContext *c, uint8_t *const state)
{
  int bit, a, b, t;
  __asm__ volatile(
    "ldrb   %[bit], [%[state]]            \n\t"
    "and    %[t], %[range], #0xC0         \n\t"
    "add    %[a], %[tables], %[bit]       \n\t"
    "add    %[a], %[a], %[t], lsl #1      \n\t"
    "ldrb   %[a], [%[a], %[lps]]          \n\t"       /* the range if it is the less probable one */
    "sub    %[t], %[range], %[a]          \n\t"
    "cmp    %[low], %[t], lsl #17         \n\t"
    "itte   hi                            \n\t"
    "subhi  %[low], %[low], %[t], lsl #17 \n\t"
    "mvnhi  %[bit], %[bit]                \n\t"
    "movls  %[a], %[t]                    \n\t"
    "ldrb   %[t], [%[tables], %[a]]       \n\t"       /* how far to shift: this table is the first */
    "add    %[b], %[tables], %[bit]       \n\t"
    "ldrb   %[b], [%[b], %[mlps]]         \n\t"
    "lsl    %[range], %[a], %[t]          \n\t"
    "lsl    %[low], %[low], %[t]          \n\t"
    "strb   %[b], [%[state]]              \n\t"
    "lsls   %[t], %[low], #16             \n\t"
    "bne    2f                            \n\t"
    "ldrh   %[t], [%[bytes]]              \n\t"       /* two bytes more, unless it is 8 past the end: then the same two again */
    "sub    %[a], %[bytes], #8            \n\t"
    "cmp    %[a], %[end]                  \n\t"
    "it     lo                            \n\t"
    "addlo  %[bytes], %[bytes], #2        \n\t"
    "sub    %[a], %[low], #1              \n\t"
    "eor    %[a], %[low], %[a]            \n\t"
    "rev    %[t], %[t]                    \n\t"
    "lsr    %[a], %[a], #15               \n\t"
    "lsr    %[t], %[t], #15               \n\t"
    "ldrb   %[a], [%[tables], %[a]]       \n\t"
    "movw   %[b], #0xFFFF                 \n\t"
    "sub    %[t], %[t], %[b]              \n\t"
    "rsb    %[a], %[a], #7                \n\t"
    "lsl    %[t], %[t], %[a]              \n\t"
    "add    %[low], %[low], %[t]          \n\t"
    "2:                                   \n\t"
    : [bit] "=&r"(bit), [low] "+&r"(c->low), [range] "+&r"(c->range), [bytes] "+&r"(c->bytestream), [a] "=&r"(a), [b] "=&r"(b), [t] "=&r"(t)
    : [state] "r"(state), [tables] "r"(ff_h264_cabac_tables), [end] "r"(c->bytestream_end),
      [lps] "I"(H264_LPS_RANGE_OFFSET), [mlps] "I"(H264_MLPS_STATE_OFFSET + 128)
    : "memory", "cc");
  return bit & 1;
}

/* the refill of the two bypass kinds below: two bytes more into low, as in the bin above */
#define IHU_REFILL                                                                            \
    "lsl    %[low], %[low], #1            \n\t"                                                 \
    "lsls   %[t], %[low], #16             \n\t"                                                 \
    "bne    2f                            \n\t"                                                 \
    "sub    %[t], %[bytes], #8            \n\t"                                                 \
    "cmp    %[t], %[end]                  \n\t"                                                 \
    "ldrh   %[t], [%[bytes]]              \n\t"                                                 \
    "it     lo                            \n\t"                                                 \
    "addlo  %[bytes], %[bytes], #2        \n\t"                                                 \
    "rev    %[t], %[t]                    \n\t"                                                 \
    "add    %[low], %[low], %[t], lsr #15 \n\t"                                                 \
    "sub    %[low], %[low], #0x10000      \n\t"                                                 \
    "add    %[low], %[low], #1            \n\t"                                                 \
    "2:                                   \n\t"

/* the sign of a level: -val if the bit is 0 (the callers give the negative level) */
#define get_cabac_bypass_sign get_cabac_bypass_sign_arm
static av_always_inline int get_cabac_bypass_sign_arm(CABACContext *c, int val)
{
  int t;
  __asm__ volatile(
    IHU_REFILL
    "subs   %[low], %[low], %[range], lsl #17 \n\t"
    "itt    mi                            \n\t"
    "addmi  %[low], %[low], %[range], lsl #17 \n\t"
    "rsbmi  %[val], %[val], #0            \n\t"
    : [low] "+&r"(c->low), [bytes] "+&r"(c->bytestream), [val] "+&r"(val), [t] "=&r"(t)
    : [range] "r"(c->range), [end] "r"(c->bytestream_end)
    : "memory", "cc");
  return val;
}

/* one bit: 1 if low is at least range, which is then taken away */
#define get_cabac_bypass get_cabac_bypass_arm
static av_always_inline int get_cabac_bypass_arm(CABACContext *c)
{
  int bit, t;
  __asm__ volatile(
    IHU_REFILL
    "mov    %[bit], #0                    \n\t"
    "cmp    %[low], %[range], lsl #17     \n\t"
    "itt    ge                            \n\t"
    "subge  %[low], %[low], %[range], lsl #17 \n\t"
    "movge  %[bit], #1                    \n\t"
    : [low] "+&r"(c->low), [bytes] "+&r"(c->bytestream), [bit] "=&r"(bit), [t] "=&r"(t)
    : [range] "r"(c->range), [end] "r"(c->bytestream_end)
    : "memory", "cc");
  return bit;
}

/* the significance map of a block, in cabac_arm.S: the loops of h264_cabac.c (DECODE_SIGNIFICANCE; LGPL 2.1 or later) with the bins done there as
 * above. The residual's copy of the stream has no end (h264_cabac.c does not copy it): the hooks below give it the slice's end first, so
 * every bin of the block stops there. Each takes a local copy of low, range, stream and end, not the context itself: were the context's
 * address known outside, the compiler would keep it in memory for every level bin too (measured: no gain then). */
int ihu_cabac_sig4(CABACContext *c, int max, uint8_t *sig, int *index, intptr_t last_minus_sig);
int ihu_cabac_sig8(CABACContext *c, uint8_t *sig, int *index, uint8_t *last, const uint8_t *sig_off);
static av_always_inline int sig4_arm(CABACContext *c, const uint8_t *end, int max, uint8_t *sig, int *index, intptr_t last_minus_sig)
{
  CABACContext t = {.low = c->low, .range = c->range, .bytestream = c->bytestream, .bytestream_end = end};
  int n = ihu_cabac_sig4(&t, max, sig, index, last_minus_sig);
  c->low = t.low; c->range = t.range; c->bytestream = t.bytestream; c->bytestream_end = end;
  return n;
}
static av_always_inline int sig8_arm(CABACContext *c, const uint8_t *end, uint8_t *sig, int *index, uint8_t *last, const uint8_t *sig_off)
{
  CABACContext t = {.low = c->low, .range = c->range, .bytestream = c->bytestream, .bytestream_end = end};
  int n = ihu_cabac_sig8(&t, sig, index, last, sig_off);
  c->low = t.low; c->range = t.range; c->bytestream = t.bytestream; c->bytestream_end = end;
  return n;
}
#define decode_significance(c, max, sig, index, last_minus_sig) sig4_arm(c, sl->cabac.bytestream_end, max, sig, index, last_minus_sig)
#define decode_significance_8x8(c, sig, index, last, sig_off) sig8_arm(c, sl->cabac.bytestream_end, sig, index, last, sig_off)
#if H264_NORM_SHIFT_OFFSET
#error the first table is another one
#endif
