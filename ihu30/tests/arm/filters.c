/* filters.c - the filters of ihu/h264/deblock.c against FFmpeg's C, on random blocks: steps small and large, all alphas and betas.
 * ONLY_C: the other half of the program, FFmpeg's table of filters without any for ARM */
#ifdef ONLY_C
#include "config.h"
#undef ARCH_ARM
#define ARCH_ARM 0
#define ff_h264dsp_init init_c
#include "libavcodec/h264dsp.c"
H264DSPContext only_c(void) { H264DSPContext c; memset(&c, 0, sizeof c); init_c(&c, 8, 1); return c; }
#else
#include "libavcodec/h264dsp.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
H264DSPContext only_c(void);
static H264DSPContext c, n;
int main(void)
{
  c = only_c(); ff_h264dsp_init(&n, 8, 1);
  static _Alignas(16) unsigned char a[64 * 26], b[64 * 26], o[64 * 26]; int bad = 0, changed = 0;
  void (*f[4][2])(uint8_t *, ptrdiff_t, int, int) = {{c.h264_v_loop_filter_luma_intra, n.h264_v_loop_filter_luma_intra}, {c.h264_h_loop_filter_luma_intra, n.h264_h_loop_filter_luma_intra},
    {c.h264_v_loop_filter_chroma_intra, n.h264_v_loop_filter_chroma_intra}, {c.h264_h_loop_filter_chroma_intra, n.h264_h_loop_filter_chroma_intra}};
  for (int k = 0; k < 4; k++) if (f[k][0] == f[k][1]) { printf("%d is the same function\n", k); bad++; }
  for (int t = 0; t < 40000; t++) {
    int base = rand() % 256, amp = 1 + rand() % (t % 5 ? 12 : 255), k = t & 3;
    for (int i = 0; i < (int)sizeof a; i++) { int v = base + rand() % amp - amp / 2; a[i] = v < 0 ? 0 : v > 255 ? 255 : v; }
    memcpy(b, a, sizeof a); memcpy(o, a, sizeof a);
    int alpha = 1 + rand() % 255, beta = 1 + rand() % 18; if (t % 7 == 0) alpha = 1 + rand() % 12;
    f[k][0](a + 64 * 8 + 16, 64, alpha, beta); f[k][1](b + 64 * 8 + 16, 64, alpha, beta);
    bad += !!memcmp(a, b, sizeof a); changed += !!memcmp(a, o, sizeof a);
  }
  printf("%d differ of 40000, %d of them changed something\n", bad, changed); return bad != 0;
}
int av_get_cpu_flags(void){return 63;}
void av_log(void*a,int b,const char*c,...){}
#endif
