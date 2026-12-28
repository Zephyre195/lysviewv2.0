/* mem.c - ihu/h264/mem.S against plain byte loops, in the emulator (test_arm.py): the source and the destination at every alignment
 * 0-31 for lengths 0 to 40 (all pairs) and 41 to 300 (32 pairs each), guard bytes around the copy (a routine that writes past its
 * length shows), the value returned, and memmove with the two areas overlapping at every distance from -260 to 260.
 * Exit status 0: all the same. */
#include <stddef.h>
#include <stdio.h>

void *h264_memcpy(void *d, const void *s, size_t n);
void *h264_memset(void *d, int c, size_t n);
void *h264_memmove(void *d, const void *s, size_t n);

#define SIZE 1024
#define BASE 320                             /* the copy starts this far in: room for the guards, and for memmove's distances */
static volatile unsigned char buf[SIZE], want[SIZE];
static unsigned char pure[SIZE], source[SIZE];
static unsigned seed = 1;
static unsigned char rnd(void) { seed = seed * 1103515245u + 12345u; return (unsigned char)(seed >> 16); }

/* the references: byte loops on volatile memory, so the compiler makes no library call of its own */
static void ref_copy(volatile unsigned char *d, const volatile unsigned char *s, size_t n) { for (size_t i = 0; i < n; i++) d[i] = s[i]; }
static void ref_set(volatile unsigned char *d, unsigned char c, size_t n) { for (size_t i = 0; i < n; i++) d[i] = c; }

static int bad, cases;
static void reset(void) { for (int i = 0; i < SIZE; i++) buf[i] = want[i] = pure[i]; }
static void done(const char *what, size_t n, int same)
{
  cases++;
  if (!same && bad++ < 10) printf("FAILED %s, length %u\n", what, (unsigned)n);
}
static int equal(void) { for (int i = 0; i < SIZE; i++) if (buf[i] != want[i]) return 0; return 1; }

int main(void)
{
  for (int i = 0; i < SIZE; i++) pure[i] = rnd(), source[i] = rnd();
  for (int so = 0; so < 32; so++)
    for (int dof = 0; dof < 32; dof++)
      for (size_t n = 0; n <= 300; n++) {
        if (n > 40 && dof != (so + (int)n) % 32) continue;      /* long lengths: 32 pairs, which still give every alignment at both ends */
        reset();
        ref_copy(want + BASE + dof, source + BASE + so, n);
        void *r = h264_memcpy((void *)(buf + BASE + dof), (const void *)(source + BASE + so), n);
        done("memcpy", n, r == (void *)(buf + BASE + dof) && equal());
      }
  for (int dof = 0; dof < 32; dof++)
    for (size_t n = 0; n <= 300; n++) {
      int c = (int)(n * 37 + dof) & 0x1ff;   /* values past 255 too: only the low byte is set */
      reset();
      ref_set(want + BASE + dof, (unsigned char)c, n);
      void *r = h264_memset((void *)(buf + BASE + dof), c, n);
      done("memset", n, r == (void *)(buf + BASE + dof) && equal());
    }
  for (int delta = -260; delta <= 260; delta++)
    for (size_t n = 0; n <= 300; n += n < 40 || n > 200 ? 1 : 80) {
      /* the destination is BASE + delta and the source BASE: they may overlap, or not, in either order */
      unsigned char tmp[SIZE];
      reset();
      for (size_t i = 0; i < n; i++) tmp[i] = pure[BASE + i];
      for (size_t i = 0; i < n; i++) want[BASE + delta + i] = tmp[i];
      void *r = h264_memmove((void *)(buf + BASE + delta), (const void *)(buf + BASE), n);
      done("memmove", n, r == (void *)(buf + BASE + delta) && equal());
    }
  printf("mem.S: %d cases, %d bad\n", cases, bad);
  return bad != 0;
}
