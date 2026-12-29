/* stand.h - what the tests of the map behind the wheel share: a made-up clock, memory, and a way to complain. Compiled for 32-bit WebAssembly, where
 * an address has four bytes as in the car. */
#pragma once
#define naked                                          /* inside.c's few lines of ARM code are left out here */
#define section(x)
#define __asm__(...)
#include "unit.h"
__attribute__((import_module("js"), import_name("say"))) void js_say(const char *s, int n);
static int bad;
static void tell_js(const char *f, ...) { char t[400]; va_list a; va_start(a, f); int n = fmt_v(t, sizeof t, f, a); va_end(a); js_say(t, n); }
#define CHECK(is, ...) do { if (!(is)) { bad++; if (bad < 12) { tell_js("  line %d: %s", __LINE__, #is); tell_js("    " __VA_ARGS__); } } } while (0)

static u32 clock_ms = 1000;
DWORD GetTickCount(void) { return clock_ms; }
DWORD GetLastError(void) { return 0; }
extern u8 __heap_base;
static u8 *heap;
static int no_memory;
void *ihu_alloc(size_t n)
{
  if (no_memory) return 0;
  if (!heap) heap = (u8 *)(((u32)&__heap_base + 4095) & ~4095u);
  u8 *p = heap;
  heap += (n + 63) & ~63u;
  if ((u32)heap > (u32)__builtin_wasm_memory_size(0) * 65536) { tell_js("  the test has no memory left"); __builtin_trap(); }
  __builtin_memset(p, 0, n);
  return p;
}
void ihu_free(void *p) { (void)p; }
void *memcpy(void *d, const void *s, size_t n) { u8 *a = d; const u8 *b = s; for (size_t i = 0; i < n; i++) a[i] = b[i]; return d; }
void *memset(void *d, int c, size_t n) { u8 *a = d; for (size_t i = 0; i < n; i++) a[i] = (u8)c; return d; }
int memcmp(const void *x, const void *y, size_t n) { const u8 *a = x, *b = y; for (size_t i = 0; i < n; i++) if (a[i] != b[i]) return a[i] - b[i]; return 0; }
static u32 seed = 1;
static u32 any(u32 below) { seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5; return below ? seed % below : seed; }
