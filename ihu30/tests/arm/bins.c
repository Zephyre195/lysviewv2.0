/* bins.c - the CABAC steps of ihu/h264/cabac_arm.h (bins, signs, bypass bins, significance map) on streams that run out.
 * Each stream is followed by the 64 bytes of padding the layer gives, and then by a page that is not readable: a read beyond the padding
 * faults. The stream pointer must get more than 4 bytes past the end, where FFmpeg notices that a slice is cut, and never more than 9. Built for the PC, the steps
 * are FFmpeg's C with the checked reader, told that the end is 8 bytes later (the significance loops as in h264_cabac.c); for the car they are cabac_arm.h. Both print one
 * checksum, and it must be the same. test_arm.py builds it both ways.
 * The significance loops and the reader's refill are FFmpeg's (LGPL 2.1 or later). */
#include "config.h"
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/mman.h>
#include "libavcodec/cabac.h"
#include "libavcodec/cabac_functions.h"

#define PAGE 4096
#define PAD 64
#define SLACK 8                          /* cabac_arm.h goes on so far past the end */

#ifdef __arm__
#define BIN(c, s) get_cabac_inline_arm(c, s)
#define BYPASS(c) get_cabac_bypass_arm(c)
#define SIGN(c, v) get_cabac_bypass_sign_arm(c, v)
#define SIG4(c, end, max, sig, idx, lms) sig4_arm(c, end, max, sig, idx, lms)
#define SIG8(c, end, sig, idx, last, off) sig8_arm(c, end, sig, idx, last, off)
#else
#define BIN(c, s) get_cabac_inline(c, s)
#define BYPASS(c) get_cabac_bypass(c)
#define SIGN(c, v) get_cabac_bypass_sign(c, v)
static int SIG4(CABACContext *c, const uint8_t *end, int max, uint8_t *sig, int *index, intptr_t lms)
{
  int n = 0, last;
  c->bytestream_end = end;
  for (last = 0; last < max - 1; last++)
    if (BIN(c, sig + last)) { index[n++] = last; if (BIN(c, sig + lms + last)) { last = max; break; } }
  if (last == max - 1) index[n++] = last;
  return n;
}
static int SIG8(CABACContext *c, const uint8_t *end, uint8_t *sig, int *index, uint8_t *last_base, const uint8_t *off)
{
  const uint8_t *last_off = ff_h264_cabac_tables + H264_LAST_COEFF_FLAG_OFFSET_8x8_OFFSET;
  int n = 0, last;
  c->bytestream_end = end;
  for (last = 0; last < 63; last++)
    if (BIN(c, sig + off[last])) { index[n++] = last; if (BIN(c, last_base + last_off[last])) { last = 64; break; } }
  if (last == 63) index[n++] = last;
  return n;
}
#endif

static uint32_t rng = 2463534242u;
static uint32_t rnd(void) { rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5; return rng; }

int main(void)
{
  uint8_t *m = mmap(0, 2 * PAGE, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
  if (m == MAP_FAILED) return 2;
  mprotect(m + PAGE, PAGE, PROT_NONE);                 /* a read beyond the padding faults */
  uint64_t sum = 0, part[5] = {0};
  long past = 0, ops = 0;                                       /* times the pointer went too far past the end, or not far enough */
  for (int trial = 0; trial < 3000; trial++) {
    int len = rnd() % 700;                             /* short streams run out soon */
    uint8_t *end = m + PAGE - PAD, *buf = end - len;
    for (uint8_t *p = buf; p < end; p++) *p = rnd();
    buf[0] &= 0x7f;                                      /* offset below range: a stream that starts as an encoder makes one */
    memset(end, 0, PAD);
    CABACContext c;
    ff_init_cabac_decoder(&c, buf, len);
#ifndef __arm__
    c.bytestream_end = end += SLACK;
#endif
    const uint8_t *stop = m + PAGE - PAD;
    int broke = 0;
    const uint8_t *base = c.bytestream;
    uint8_t st[1024];
    for (int i = 0; i < 1024; i++) st[i] = rnd() % 126;     /* states 0..125 are pStateIdx 0..62 with the MPS bit: the only ones a slice holds */
    int idx[64];
    for (int k = 0; k < 4000; k++) {
      uint32_t r = rnd();
      switch (r % 5) {
      case 0: part[0] = part[0] * 31 + BIN(&c, st + (r >> 8) % 1000); break;
      case 1: part[1] = part[1] * 31 + SIGN(&c, (int)(r >> 8) - 99999); break;
      case 2: part[2] = part[2] * 31 + BYPASS(&c); break;
      case 3: {
        static const int max[3] = {4, 15, 16};
        int n = SIG4(&c, end, max[(r >> 8) % 3], st + (r >> 12) % 400, idx, (r >> 20) % 400);
        part[3] = part[3] * 1000003 + n; for (int j = 0; j < n; j++) part[3] = part[3] * 37 + idx[j];
        break;
      }
      default: {
        static uint8_t off[63];
        if (k == 0 || (r >> 8) % 64 == 0) for (int j = 0; j < 63; j++) off[j] = rnd() % 63;
        int n = SIG8(&c, end, st + (r >> 12) % 400, idx, st + 500 + (r >> 20) % 300, off);
        part[4] = part[4] * 1000003 + n; for (int j = 0; j < n; j++) part[4] = part[4] * 37 + idx[j];
        break;
      }
      }
      sum = sum * 7 + (uint32_t)c.low + (uint32_t)c.range;
      if (c.low < 0 || c.low >= (c.range << 17)) { broke = 1; break; }  /* random bytes can break the offset < range rule; then the trial ends, the same in both builds */
      ops++;
      if (c.bytestream > stop + SLACK + 1 && c.bytestream > base) past++;
    }
    if (!broke && c.bytestream <= stop + 4) past++;
  }
  for (int i = 0; i < 5; i++) sum = sum * 1000033 + part[i];
  printf("%016llx %ld %ld", (unsigned long long)sum, past, ops);
  for (int i = 0; i < 5; i++) printf(" %llx", (unsigned long long)part[i]);
  printf("\n");
  return past != 0;
}
