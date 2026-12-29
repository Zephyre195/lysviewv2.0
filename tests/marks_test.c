/* marks_test.c - what ../view/carplay.c remembers of the map from one start to the next, with files that are only names in memory. */
#include "stand.h"
#include "../view/carplay.c"

volatile int map_state, map_kind, map_chip, display_state, video_failed, own_picture;
volatile unsigned video_pictures, screen_drawn, map_pictures;
void (*volatile video_came)(void);
const wchar_t *g_data = L"";
void *(*copy_fast)(void *, const void *, size_t);
static int wanted_is, was_on = -1;
int map_wanted(void) { return wanted_is; }
void map_was_on(int kind) { was_on = kind; wanted_is = 1; }
static wchar_t file[32][64]; static int used[32];
static int same(const wchar_t *a, const wchar_t *b) { while (*a && *a == *b) a++, b++; return *a == *b; }
static int find(const wchar_t *n) { for (int i = 0; i < 32; i++) if (used[i] && same(file[i], n)) return i; return -1; }
DWORD GetFileAttributesW(LPCWSTR n) { return find(n) < 0 ? 0xFFFFFFFFu : 0; }
HANDLE CreateFileW(LPCWSTR n, DWORD a, DWORD b, void *c, DWORD d, DWORD e, HANDLE f)
{
  (void)a; (void)b; (void)c; (void)d; (void)e; (void)f;
  if (find(n) >= 0) return (HANDLE)9;
  for (int i = 0; i < 32; i++) if (!used[i]) { int k = 0; for (; n[k] && k < 63; k++) file[i][k] = n[k]; file[i][k] = 0; used[i] = 1; return (HANDLE)9; }
  return INVALID_HANDLE_VALUE;
}
BOOL CloseHandle(HANDLE h) { (void)h; return 1; }
BOOL DeleteFileW(LPCWSTR n) { int i = find(n); if (i >= 0) used[i] = 0; return i >= 0; }
int wsprintfW(LPWSTR o, LPCWSTR f, ...) { va_list a; va_start(a, f); int n = 0; for (int k = 0; k < 2; k++) for (const wchar_t *s = va_arg(a, const wchar_t *); *s; s++) o[n++] = *s; o[n] = 0; va_end(a); return n; }
static void start(void) { was_on = -1; wanted_is = 0; map_state = 0; map_remembered(); }

static void off_at_first(void) { start(); CHECK(was_on < 0 && !map_state); CHECK(rate(1) == 60, "CarPlay gets fewer pictures though there is no map"); choices_remembered(); CHECK(!map_chip); }
static void kinds(void) { for (int k = 0; k < KINDS; k++) { map_mark(1, k); start(); CHECK(was_on == k); } map_mark(0, 0); start(); CHECK(was_on < 0); }
static void slower(void) { wanted_is = 1; CHECK(rate(1) == 30 && rate(0) == 60); }
static void went_down_once(void) { map_mark(1, 0); map_trying(1); start(); CHECK(was_on == 0); map_trying(0); start(); CHECK(was_on == 0); CHECK(!has_mark(L"map-try") && !has_mark(L"map-try-2")); }
static void went_down_twice(void) { map_mark(1, 2); map_trying(1); start(); CHECK(was_on == 2); map_trying(1); start(); CHECK(was_on < 0 && map_state == MAP_GIVEN_UP, "on again after the unit went down twice"); start(); CHECK(was_on < 0, "on again at the start after that"); }
static void decoder_went_down(void) { keep_mark(L"soft-try", 1); choices_remembered(); CHECK(map_chip == 1 && has_mark(L"chip-map") && !has_mark(L"soft-try")); }
typedef void (*fn)(void);
static const struct { const char *name; fn f; } CASES[] = { { "off_at_first", off_at_first }, { "kinds", kinds }, { "slower", slower }, { "went_down_once", went_down_once }, { "went_down_twice", went_down_twice }, { "decoder_went_down", decoder_went_down } };
__attribute__((export_name("count"))) int cases(void) { return sizeof CASES / sizeof *CASES; }
__attribute__((export_name("test"))) int test(int i) { tell_js("marks: %s", CASES[i].name); CASES[i].f(); return bad; }
