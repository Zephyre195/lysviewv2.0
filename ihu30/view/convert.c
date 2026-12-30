/* convert.c - a row of the iPhone's map (BT.601, 0 to 255, as its stream says) into blue, green, red and opaque, sixteen dots at a time with the
 * processor's vector unit: dot by dot it took 23 ms for each picture on a 3.2. Compiled with -mfpu=neon, this file alone.
 * From Lysview 2 for the IHU 3.2, by Zephyre195 (GNU General Public License version 2), changed for FFmpeg's pictures and this stream's colours. */
#include <arm_neon.h>
#include "unit.h"

void row_colours(u32 *to, const u8 *y, const u8 *u, const u8 *v, int n)      /* one u and v for two dots; what is left of n over a multiple of 16 is not done */
{
  const int16x8_t middle = vdupq_n_s16(128);
  uint8x16x4_t out;
  out.val[3] = vdupq_n_u8(255);
  for (; n >= 16; n -= 16, to += 16, y += 16, u += 8, v += 8) {
    const uint8x16_t l = vld1q_u8(y);
    const int16x8_t cu = vsubq_s16(vreinterpretq_s16_u16(vmovl_u8(vld1_u8(u))), middle), cv = vsubq_s16(vreinterpretq_s16_u16(vmovl_u8(vld1_u8(v))), middle);
    const int16x8_t a = vreinterpretq_s16_u16(vshll_n_u8(vget_low_u8(l), 6)), b = vreinterpretq_s16_u16(vshll_n_u8(vget_high_u8(l), 6));      /* all in 1/64 */
    const int16x8_t blue = vmulq_n_s16(cu, 113), red = vmulq_n_s16(cv, 90), green = vmlaq_n_s16(vmulq_n_s16(cu, -22), cv, -46);
    const int16x8x2_t bb = vzipq_s16(blue, blue), gg = vzipq_s16(green, green), rr = vzipq_s16(red, red);
    out.val[0] = vcombine_u8(vqrshrun_n_s16(vqaddq_s16(a, bb.val[0]), 6), vqrshrun_n_s16(vqaddq_s16(b, bb.val[1]), 6));
    out.val[1] = vcombine_u8(vqrshrun_n_s16(vqaddq_s16(a, gg.val[0]), 6), vqrshrun_n_s16(vqaddq_s16(b, gg.val[1]), 6));
    out.val[2] = vcombine_u8(vqrshrun_n_s16(vqaddq_s16(a, rr.val[0]), 6), vqrshrun_n_s16(vqaddq_s16(b, rr.val[1]), 6));
    vst4q_u8((u8 *)to, out);
  }
}
