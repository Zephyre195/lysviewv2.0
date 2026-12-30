/* display_test.c - ../view/display.c with a made-up display chip. After every step the whole chip is compared with what it was: only the two
 * addresses of the driver display's layer, and the order of that output, may ever be written. */
#include "stand.h"
#include "../view/display.c"

enum { PHYS = 0x80000000, PHYS_BYTES = 48 << 20, CAR_A = 0x80400000, CAR_B = 0x80600000, MID = 0x80800000, SPARE7 = 0x80C00000, PIECE = 0x81800000 };
static u8 *ram, *chip, *clocks, *chip_was;
static int maps, pieces, threads, no_piece, no_lib, no_picture, unclocked, chip_mapped;
static DWORD (*thread)(void *); static void *thread_arg;
static void (*script)(int step);
static int step_no;
static u8 luma[640 * 384], chroma[640 * 192];
volatile unsigned map_pictures = 1;
#define R(at) (*(u32 *)(chip + (at)))

const u8 *map_look(const u8 **uv, int *w, int *h) { if (no_picture) return 0; *uv = chroma; *w = 640; *h = 384; return luma; }
void keep_mark(const wchar_t *n, int on) { (void)n; (void)on; }
int has_mark(const wchar_t *n) { (void)n; return 0; }
void touch_stack(int n) { (void)n; }
static void *copy_c(void *d, const void *s, size_t n) { return memcpy(d, s, n); }
void *(*copy_fast)(void *, const void *, size_t) = copy_c;
void copy_large(u8 *to, const u8 *from, u32 n) { memcpy(to, from, n); }
void row_colours(u32 *to, const u8 *y, const u8 *uv, int n) { (void)uv; for (int i = 0; i < (n & ~15); i++) to[i] = 0xFF000000u | y[i] * 0x10101u; }
HANDLE thread_start(const char *name, DWORD (*fn)(void *), void *arg, DWORD stack, int priority) { (void)name; (void)stack; (void)priority; threads++; thread = fn; thread_arg = arg; return (HANDLE)1; }

static BOOL unit_memory(HANDLE m, DWORD what, void *in, DWORD n, void *out, DWORD on, DWORD *got)
{
  u32 *q = in;
  (void)m; (void)n; (void)on; (void)got;
  if (what == 2) { maps--; return 1; }
  u32 at = q[0], bytes = q[1];
  maps++;
  if (at == CLOCKS) { *(u32 *)out = (u32)clocks; return 1; }
  if (at == DU) { chip_mapped++; CHECK(!unclocked, "a chip without a clock is read"); *(u32 *)out = (u32)chip; return 1; }
  CHECK(at >= PHYS && bytes <= PHYS_BYTES && at - PHYS <= PHYS_BYTES - bytes, "%x, %x bytes", at, bytes);
  *(u32 *)out = (u32)ram + (at - PHYS);
  return 1;
}
static HANDLE load_kernel(const wchar_t *n) { (void)n; return (HANDLE)7; }
static void *piece_make(int w, int h, u32 *about) { (void)about; CHECK(w * h * 4 <= 4 << 20, "%d x %d", w, h); if (no_piece) return 0; pieces++; return (void *)PIECE; }
static void *piece_end(void *p) { (void)p; CHECK(R(0x220) - PIECE >= 4 << 20 && R(0x224) - PIECE >= 4 << 20, "memory is given back while it is on show"); pieces--; return 0; }
static u32 piece_where(void *p) { return (u32)p; }
HANDLE dll_load(const char *n) { return no_lib && n[0] == 'l' ? 0 : (HANDLE)1; }
void *dll_function(HANDLE d, const char *n)
{
  (void)d;
  return str_eq(n, "LoadKernelLibrary") ? (void *)load_kernel : str_eq(n, "KernelLibIoControl") ? (void *)unit_memory : str_eq(n, "NGFX_CreatePixmapSurface") ? (void *)piece_make
       : str_eq(n, "NGFX_DeletePixmapSurface") ? (void *)piece_end : (void *)piece_where;
}

static void compare(void)
{
  for (u32 i = 0; i < DU_BYTES; i += 4) if (i != 0x220 && i != 0x224 && i != 0x11024) CHECK(R(i) == *(u32 *)(chip_was + i), "the chip's %x was written: %x", i, R(i));
}
void Sleep(DWORD ms)
{
  clock_ms += ms;
  if (step_no % 16 == 0) compare();
  if (script) script(++step_no);
  if (step_no > 20000) { tell_js("  it does not end"); __builtin_trap(); }
}
static u32 word_at(u32 phys) { return *(u32 *)(ram + (phys - PHYS)); }
static void fill(u32 at, u32 v) { for (u32 i = 0; i < 640 * 480; i++) ((u32 *)(ram + (at - PHYS)))[i] = v; }
static int filled(u32 at, u32 v) { for (u32 i = 0; i < 640 * 480; i++) if (((u32 *)(ram + (at - PHYS)))[i] != v) return 0; return 1; }
static void layer(int n, u32 a, u32 b, int w, int h) { u32 r = (u32)n * 0x100; R(r + 4) = (u32)w; R(r + 0x10) = (u32)w; R(r + 0x14) = (u32)h; R(r + 0x20) = a; R(r + 0x24) = b; R(r + 0x90) = 1; }
static void unit(void)
{
  ram = ihu_alloc(PHYS_BYTES); chip = ihu_alloc(DU_BYTES); chip_was = ihu_alloc(DU_BYTES); clocks = ihu_alloc(4096);
  *(u32 *)(clocks + 0x1C4) = 1u << 22;                 /* the third output stands still */
  R(0x11020) = 0x50001; R(0x11024) = 0x20;
  R(0x44) = 768; R(0x4C) = 1024; R(0x30044) = 640; R(0x3004C) = 480;
  layer(1, MID, MID + 0x400000, 768, 1024); layer(5, MID + 0x800000, 0, 768, 1024); layer(2, CAR_A, CAR_B, 640, 480); layer(7, SPARE7, 0, 1024, 1024);
  fill(CAR_A, 0xFFAA0001); fill(CAR_B, 0xFFBB0002); fill(MID, 0xFFCC0003);
  memset(luma, 0x55, sizeof luma); memset(chroma, 0x80, sizeof chroma);
  memcpy(chip_was, chip, DU_BYTES);
}
static void run(void) { step_no = 0; if (thread) { DWORD (*f)(void *) = thread; thread = 0; f(thread_arg); } }
static int cars(void) { return R(0x220) == CAR_A && R(0x224) == CAR_B; }
static int led(void) { return R(0x220) == R(0x224) && !cars(); }

static int seen;
static void s_plain(int n) { map_pictures++; if (n == 40) { seen = led(); u32 at = R(0x220) + 200 * 640 * 4; CHECK(word_at(at + 1280) == 0xFF555555u, "the map's colour is %x", word_at(at + 1280)); CHECK(word_at(R(0x220)) == 0xFF000000u, "above the map: %x", word_at(R(0x220))); } if (n == 60) display_show(0); }
static void s_crash(int n) { map_pictures = 1; if (n > 5 && n % 60 == 0 && n < 2400) { display_crashed(); CHECK(cars(), "not the car's after a crash"); } if (n == 2470) { seen = led(); CHECK(aside.again == 0, "counted as the car's doing: %u", aside.again); CHECK(!aside_never, "it paints over the car's now"); display_show(0); } }
static void s_set_up(int n) { if (n == 30) { R(0x220) = CAR_A + 0x1000000; R(0x224) = CAR_B + 0x1000000; } if (n == 100) seen = led(); if (n == 110) display_show(0); }
static void s_storm(int n) { if (n % 30 == 0) { R(0x220) = CAR_A; R(0x224) = CAR_B; } if (n == 1500) display_show(0); }
static void s_hides(int n) { map_pictures++; if (n == 3) seen = R(0x11024) == 0x20; if (n > 3 && n % 20 == 0 && R(0x11024)) { R(0x11024) = 0; seen++; } if (n == 3000) display_show(0); }
static void s_killed(int n) { if (n == 30) { seen = led(); __builtin_memset(&aside, 0, sizeof aside); du = 0; wanted = 9; } }
static void s_gone(int n) { no_picture = n > 30 && n < 60; map_pictures++; if (n == 45) seen = cars(); if (n == 80) { seen += led(); display_show(0); } }
static void s_off(int n) { if (n == 60) display_show(0); }

/* cases */
static void plain(void) { display_show(DISPLAY_MAP); script = s_plain; run(); CHECK(seen); CHECK(cars()); CHECK(R(0x11024) == 0x20); CHECK(filled(CAR_A, 0xFFAA0001) && filled(CAR_B, 0xFFBB0002) && filled(MID, 0xFFCC0003)); CHECK(!pieces); CHECK(display_state == DISPLAY_OFF); }
static void not_asked(void) { CHECK(!threads && !maps && !chip_mapped); display_show(0); CHECK(!threads && !maps); }
static void quick_off(void) { display_show(DISPLAY_MAP); display_show(0); script = s_off; run(); CHECK(display_state == DISPLAY_OFF); CHECK(cars()); CHECK(step_no < 60, "it went on for %d steps after it was turned off", step_no); }
static void crash(void) { display_show(DISPLAY_MAP); script = s_crash; run(); CHECK(seen); CHECK(cars()); CHECK(filled(CAR_A, 0xFFAA0001) && filled(CAR_B, 0xFFBB0002)); }
static void crash_unused(void) { display_crashed(); CHECK(!memcmp(chip, chip_was, DU_BYTES)); }
static void set_up_again(void) { display_show(DISPLAY_MAP); script = s_set_up; run(); CHECK(seen); CHECK(R(0x220) == CAR_A + 0x1000000 && R(0x224) == CAR_B + 0x1000000, "%x %x", R(0x220), R(0x224)); }
static void set_up_storm(void) { display_show(DISPLAY_MAP); script = s_storm; run(); CHECK(cars()); CHECK(filled(CAR_A, 0xFFAA0001) && filled(CAR_B, 0xFFBB0002)); CHECK(!pieces); }
static void hidden(void) { R(0x11024) = 0; display_show(DISPLAY_MAP); script = s_hides; run(); CHECK(seen >= 2 && seen <= 21, "shown %d times against the car's will", seen); CHECK(cars()); CHECK(filled(CAR_A, 0) && filled(CAR_B, 0), "an old map of the car's comes back"); }
static void killed(void) { display_show(DISPLAY_MAP); script = s_killed; run(); CHECK(seen); CHECK(led(), "the test is wrong"); display_state = 0; aside_never = 0; step_no = 0; display_show(DISPLAY_MAP); script = s_off; run(); CHECK(cars(), "%x %x", R(0x220), R(0x224)); CHECK(filled(CAR_A, 0xFFAA0001) && filled(CAR_B, 0xFFBB0002)); }
static void no_picture_for_a_while(void) { display_show(DISPLAY_MAP); script = s_gone; run(); CHECK(seen == 2, "%d", seen); CHECK(cars()); }
static void spare_layer(void) { no_piece = 1; display_show(DISPLAY_MAP); script = s_plain; run(); CHECK(seen); CHECK(cars()); CHECK(filled(SPARE7, 0)); }
static void painted_over(void) { no_piece = 1; fill(SPARE7, 5); layer(7, 0, 0, 0, 0); memcpy(chip_was, chip, DU_BYTES); display_show(DISPLAY_MAP); script = s_off; run(); CHECK(cars()); CHECK(filled(CAR_A, 0xFFAA0001) && filled(CAR_B, 0xFFBB0002), "the car's own map is not back"); }
static void other_unit(void) { no_lib = 1; display_show(DISPLAY_MAP); CHECK(display_state == DISPLAY_NONE && !threads && !maps); }
static void no_clock(void) { unclocked = 1; *(u32 *)(clocks + 0x1C4) = 7u << 22; display_show(DISPLAY_MAP); script = s_off; run(); CHECK(!chip_mapped); CHECK(!memcmp(chip, chip_was, DU_BYTES)); }
static void no_second_screen(void) { R(0x11024) = 0; layer(2, 0, 0, 0, 0); memcpy(chip_was, chip, DU_BYTES); display_show(DISPLAY_MAP); run(); CHECK(display_state == DISPLAY_NONE); CHECK(!memcmp(chip, chip_was, DU_BYTES)); }
static void odd_registers(void)
{
  for (int k = 0; k < 400; k++) {
    for (u32 i = 0x200; i < 0x300; i += 4) R(i) = any(3) ? any(0) : any(4096);
    if (any(2)) { R(0x220) = CAR_A; R(0x224) = any(2) ? CAR_B : any(0); }
    static plane p[MOST_PLANES];
    int n = planes(p, 1);
    for (int i = 0; i < n; i++) CHECK(!p[i].bytes || (p[i].at >= RAM && p[i].bytes <= MOST_BYTES && p[i].at + p[i].bytes <= RAM_END), "%x %x", p[i].at, p[i].bytes);
  }
}
typedef void (*fn)(void);
static const struct { const char *name; fn f; } CASES[] = { { "plain", plain }, { "not_asked", not_asked }, { "quick_off", quick_off }, { "crash", crash }, { "crash_unused", crash_unused }, { "set_up_again", set_up_again },
  { "set_up_storm", set_up_storm }, { "hidden", hidden }, { "killed", killed }, { "no_picture_for_a_while", no_picture_for_a_while }, { "spare_layer", spare_layer }, { "painted_over", painted_over }, { "other_unit", other_unit },
  { "no_clock", no_clock }, { "no_second_screen", no_second_screen }, { "odd_registers", odd_registers } };
__attribute__((export_name("count"))) int cases(void) { return sizeof CASES / sizeof *CASES; }
__attribute__((export_name("test"))) int test(int i) { unit(); tell_js("display: %s", CASES[i].name); CASES[i].f(); if (i != 15) compare(); return bad; }
