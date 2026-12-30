/* map_test.c - ../view/map.c with a made-up DiPO.exe. Every write into it is looked at: only our own memory there, and the server's two pointers. */
#include "stand.h"
#include "../view/inside.h"
static u8 code_is[64] __attribute__((aligned(4))) = { 1, 2, 3 };      /* in place of what the linker puts between the two */
#define inside_begin code_is
#define inside_end (code_is + sizeof code_is)
#include "../view/map.c"

enum { LIBRARY = 0x41000000, LIB_BYTES = 0xB0000, CLIENT = 0x42000000, SERVER = 0x43000000, OURS = 0x44000000, OURS_BYTES = 4 << 20 };
static u8 *library_is, *ours_is;
static u32 import_is, client_is, server_is[16], given, writes, server_writes;
static int no_room, half, shows, hides, started, pushed, keys, stopped, marked_on = -1, trying_is = -1;
volatile int display_state, map_failed, map_chip, map_lost;
volatile unsigned map_pictures;
static int room_is = 8;

static u8 *part(u8 *is, u32 base, u32 bytes, u32 at, u32 n) { return is && n <= bytes && at >= base && at - base <= bytes - n ? is + (at - base) : 0; }
static u8 *place(u32 at, u32 n)
{
  u8 *p = part((u8 *)&import_is, UI_IMPORT, 4, at, n);
  if (!p) p = part(library_is, LIBRARY, LIB_BYTES, at, n);
  if (!p) p = part((u8 *)&client_is, CLIENT, 4, at, n);
  if (!p) p = part((u8 *)server_is, SERVER, sizeof server_is, at, n);
  if (!p && given) p = part(ours_is, OURS, given, at, n);
  return p;
}
int dipo_peek(u32 at, void *to, u32 n) { u8 *p = place(at, n); if (p) memcpy(to, p, n); return p != 0; }
int dipo_poke(u32 at, const void *from, u32 n)
{
  u8 *p = place(at, n);
  int server = at == SERVER + SERVER_COPY || at == SERVER + SERVER_SESSION;
  writes++; server_writes += server;
  CHECK(p && (at >= OURS || (server && n == 4)), "a write to %x, %u bytes", at, n);
  if (!p) return 0;
  memcpy(p, from, half ? 100 : n);
  return 1;
}
HANDLE dipo_process(void) { return (HANDLE)5; }
static void *get(HANDLE h, void *at, DWORD n, DWORD how, DWORD may) { (void)h; (void)at; (void)how; (void)may; if (no_room) return 0; CHECK(given + n <= OURS_BYTES); u32 a = OURS + given; given += (n + 0xFFFF) & ~0xFFFFu; return (void *)a; }
static BOOL flush(HANDLE h, const void *at, DWORD n) { (void)h; (void)at; (void)n; return 1; }
HANDLE dll_load(const char *n) { (void)n; return (HANDLE)1; }
void *dll_function(HANDLE d, const char *n) { (void)d; return str_eq(n, "VirtualAllocEx") ? (void *)get : (void *)flush; }
void inside_info(void) {} void inside_session(void) {} void inside_setup(void) {}
u32 inside_reader(inside *p) { (void)p; return 0; }
void display_show(int what) { if (what) { shows++; display_state = DISPLAY_MAP; } else { hides++; display_state = 0; } }
void map_mark(int is, int kind) { (void)kind; marked_on = is; }
void map_trying(int is) { trying_is = is; }
void keep_mark(const wchar_t *n, int is) { (void)n; (void)is; }
void map_start(int w, int h, int x, int y, int cw, int ch) { (void)x; (void)y; CHECK(w >= 16 && h >= 16 && w <= 1280 && h <= 1024 && cw <= w && ch <= h, "%d x %d", w, h); started++; }
void map_push(const u8 *p, u32 n, u32 ts, int config) { u32 sum = 0; (void)ts; for (u32 i = 0; i < n; i++) sum += p[i]; if (config) { CHECK(n <= INSIDE_SETTINGS + 64); } else { pushed++; map_pictures++; } keys += (int)(sum & 0); }
int map_room(void) { return room_is; }
void map_stop(void) { stopped++; }
void set_start_codes(u8 *p, u32 n) { u32 i = 0; while (i + 4 <= n) { u32 k = (u32)p[i] << 24 | p[i + 1] << 16 | p[i + 2] << 8 | p[i + 3]; if (!k || k > n - i - 4) return; p[i] = p[i + 1] = p[i + 2] = 0; p[i + 3] = 1; i += 4 + k; } }

#define IT ((inside *)(void *)(ours_is + (there - OURS)))
static void unit(void)
{
  library_is = ihu_alloc(LIB_BYTES); ours_is = ihu_alloc(OURS_BYTES);
  import_is = LIBRARY + UI_AT; client_is = SERVER;
  *(u32 *)(void *)(library_is + CLIENT_AT) = CLIENT;
  server_is[SERVER_COPY / 4] = LIBRARY + COPY_AT; server_is[SERVER_SESSION / 4] = LIBRARY + SESSION_AT;
  u32 sum = 0x811C9DC5u, last = 0;                     /* a library with the checksum that is asked for: its last word makes it so */
  for (u32 i = 0; i < sizeof CODE / sizeof *CODE; i++) for (u32 k = 0; k < CODE[i].words; k++) { last = CODE[i].at + 4 * k; if (i + 1 < sizeof CODE / sizeof *CODE || k + 1 < CODE[i].words) sum = (sum ^ *(u32 *)(void *)(library_is + last)) * 0x01000193u; }
  *(u32 *)(void *)(library_is + last) = sum ^ (CODE_SUM * 0x359C449Bu);
}
static int phone_is;
static void beats(int n) { while (n--) { clock_ms += 10; map_beat(clock_ms, phone_is ? 3 : 1); } }

/* what the iPhone sends */
static u8 bits[64]; static int bit_n;
static void put(u32 v, int n) { while (n--) { if (v >> n & 1) bits[bit_n / 8] |= (u8)(0x80 >> bit_n % 8); bit_n++; } }
static void ue(u32 v) { int n = 0; for (u32 t = v + 1; t >>= 1; ) n++; put(0, n); put(v + 1, n + 1); }
static u32 avcc(u8 *o, int wide, int high)
{
  memset(bits, 0, sizeof bits); bit_n = 0;
  put(0x67, 8); put(66, 8); put(0xC0, 8); put(30, 8); ue(0); ue(0); ue(2); ue(1); put(0, 1); ue((u32)wide / 16 - 1); ue((u32)high / 16 - 1); put(1, 1); put(1, 1); put(0, 1); put(0, 1); put(1, 1);
  u32 n = (u32)(bit_n + 7) / 8, k = 0;
  o[k++] = 1; o[k++] = 66; o[k++] = 0xC0; o[k++] = 30; o[k++] = 0xFF; o[k++] = 0xE1; o[k++] = 0; o[k++] = (u8)n; memcpy(o + k, bits, n); k += n;
  o[k++] = 1; o[k++] = 0; o[k++] = 4; o[k++] = 0x68; o[k++] = 0xCE; o[k++] = 0x3C; o[k++] = 0x80;
  return k;
}
static void ring_word(u32 v) { u8 *r = place((u32)IT->ring, INSIDE_RING); *(u32 *)(void *)(r + (IT->put & (INSIDE_RING - 1))) = v; IT->put += 4; }
static void record_in(const u8 *p, u32 n, u32 kind) { ring_word(n); ring_word(kind); for (u32 i = 0; i < n; i += 4) { u32 v = 0; memcpy(&v, p + i, n - i < 4 ? n - i : 4); ring_word(v); } }
static void sends(int type, u32 n) { static u8 b[70000]; b[0] = 0; b[1] = (u8)(n >> 16); b[2] = (u8)(n >> 8); b[3] = (u8)n; b[4] = (u8)type; b[5] = 0x88; for (u32 i = 6; i < n + 4; i++) b[i] = (u8)(i | 1); record_in(b, n + 4, 0); }
static void stream_comes(void) { u8 a[64]; IT->sessions++; IT->infos++; phone_is = 1; beats(20); IT->asked++; IT->start = IT->put; IT->came++; record_in(a, avcc(a, 640, 384), 1); sends(0x65, 900); }
static void on_and_live(void) { map_set(1, KIND_ALL); beats(60); CHECK(there, "not put in: state %d", map_state); if (!there) return; stream_comes(); beats(40); CHECK(map_state == MAP_LIVE, "state %d", map_state); }
static int untouched(void) { return server_is[SERVER_COPY / 4] == LIBRARY + COPY_AT && server_is[SERVER_SESSION / 4] == LIBRARY + SESSION_AT; }

static void not_asked(void) { phone_is = 1; beats(3000); CHECK(!writes && !given && !shows, "%u writes though it is off", writes); CHECK(!map_wanted()); CHECK(map_state == MAP_OFF); }
static void live(void) { on_and_live(); CHECK(shows == 1 && started == 1 && pushed == 1, "%d %d %d", shows, started, pushed); CHECK(server_writes == 2, "%u", server_writes); for (int i = 0; i < 300; i++) { sends(0x41, 100 + any(60000)); beats(3); } CHECK(pushed == 301, "%d", pushed); CHECK(map_state == MAP_LIVE); CHECK(IT->on == 1); CHECK(!IT->key_wanted, "the iPhone is asked for a whole picture"); }
static void turned_off(void) { on_and_live(); map_set(0, 0); beats(3); CHECK(!IT->on); CHECK(display_state == 0 && hides); CHECK(map_state == MAP_OFF && marked_on == 0); int n = shows; for (int i = 0; i < 20; i++) { sends(0x41, 500); beats(5); } CHECK(shows == n); map_set(1, 0); beats(40); CHECK(map_state == MAP_LIVE, "on again: %d", map_state); }
static void other_library(void) { library_is[0x10D4] ^= 1; map_set(1, 0); beats(200); CHECK(map_state == MAP_OTHER && !map_wanted() && marked_on == 0, "%d", map_state); CHECK(!writes && !given && untouched()); }
static void other_program(void) { static u32 x[4]; (void)x; server_is[SERVER_COPY / 4] = LIBRARY + 0x5000; map_set(1, 0); beats(200); CHECK(map_state == MAP_OTHER, "%d", map_state); CHECK(!writes); }
static void older_one(void) { map_set(1, 0); beats(20); u32 first = there; IT->magic = INSIDE_MAGIC - 1; map_gone(); beats(40); CHECK(there && there != first, "2.0.2's code is used on"); CHECK(IT->magic == INSIDE_MAGIC); CHECK(map_state == MAP_WAITS || map_state == MAP_REPLUG || map_state == MAP_ASKED || map_state == MAP_NONE, "%d", map_state); }
static void there_already(void) { map_set(1, 0); beats(20); u32 first = there, n = given; map_gone(); beats(40); CHECK(there == first && given == n); }
static void no_memory_there(void) { no_room = 1; map_set(1, 0); beats(200); CHECK(map_state == MAP_CLOSED && !map_wanted()); CHECK(untouched() && !writes); }
static void half_arrives(void) { half = 1; map_set(1, 0); beats(200); CHECK(map_state == MAP_CLOSED, "%d", map_state); CHECK(untouched(), "the car's program is led to code that is not whole"); }
static void no_memory_here(void) { no_memory = 1; map_set(1, 0); beats(200); CHECK(map_state == MAP_CLOSED); CHECK(untouched() && !writes); no_memory = 0; }
static void no_server_yet(void) { client_is = 0; map_set(1, 0); beats(200); CHECK(!writes && map_state == MAP_WAITS); client_is = SERVER; beats(30); CHECK(there != 0); }
static void new_server(void) { on_and_live(); server_is[SERVER_COPY / 4] = LIBRARY + COPY_AT; server_is[SERVER_SESSION / 4] = LIBRARY + SESSION_AT; beats(10); CHECK(!untouched()); server_is[SERVER_COPY / 4] = 0x1234; u32 n = server_writes; beats(50); CHECK(server_writes == n, "a server that is not known is written to"); }
static void never_connects(void) { map_set(1, 0); beats(60); for (int i = 0; i < 6 && map_wanted(); i++) { IT->infos++; beats(700); } CHECK(map_state == MAP_GIVEN_UP && !map_wanted() && marked_on == 0, "%d", map_state); CHECK(!IT->on, "still on in the car's program"); }
static void accept_failed(void) { map_set(1, 0); beats(60); IT->infos++; IT->sessions++; IT->asked++; phone_is = 1; beats(60); CHECK(!stream, "a stream that never came is taken for one"); CHECK(!shows); stream_comes(); beats(40); CHECK(map_state == MAP_LIVE, "%d", map_state); }
static void unplugged(void) { on_and_live(); phone_is = 0; beats(40); CHECK(display_state == 0); CHECK(map_state == MAP_WAITS, "%d", map_state); IT->ended++; beats(20); stream_comes(); beats(40); CHECK(map_state == MAP_LIVE, "again: %d", map_state); }
static void program_ends(void) { on_and_live(); u32 n; map_gone(); given = 0; client_is = 0; display_state = 0; n = writes; beats(300); CHECK(writes == n, "written to a program that has ended"); CHECK(map_state == MAP_WAITS); }
static void too_slow(void) { on_and_live(); room_is = 0; u32 was = IT->put; for (int i = 0; i < 40; i++) sends(0x41, 60000); CHECK(IT->put - was > INSIDE_RING); room_is = 8; beats(40); CHECK(map_state == MAP_REPLUG, "%d", map_state); CHECK(display_state == 0, "an old picture stays on show"); CHECK(!IT->key_wanted); }
static void rubbish(void)
{
  on_and_live();
  u8 b[700];
  for (int i = 0; i < 6000; i++) {
    u32 n = 1 + any(600), kind = any(3);
    if (kind == 1 && any(2)) n = avcc(b, 16 * (1 + (int)any(90)), 16 * (1 + (int)any(70))); else for (u32 k = 0; k < n; k++) b[k] = (u8)any(0);
    if (kind == 1) for (int k = (int)any(4); k > 0; k--) b[any(n)] ^= (u8)(1 << any(8));
    if (any(40) == 0) { ring_word(any(0)); ring_word(any(3)); } else record_in(b, n, kind);
    beats(1 + (int)any(3));
  }
  CHECK(!IT->key_wanted);
}
typedef void (*fn)(void);
static const struct { const char *name; fn f; } CASES[] = { { "not_asked", not_asked }, { "live", live }, { "turned_off", turned_off }, { "other_library", other_library }, { "other_program", other_program }, { "older_one", older_one }, { "there_already", there_already },
  { "no_memory_there", no_memory_there }, { "half_arrives", half_arrives }, { "no_memory_here", no_memory_here }, { "no_server_yet", no_server_yet }, { "new_server", new_server }, { "never_connects", never_connects }, { "accept_failed", accept_failed },
  { "unplugged", unplugged }, { "program_ends", program_ends }, { "too_slow", too_slow }, { "rubbish", rubbish } };
__attribute__((export_name("count"))) int cases(void) { return sizeof CASES / sizeof *CASES; }
__attribute__((export_name("test"))) int test(int i) { unit(); tell_js("map: %s", CASES[i].name); CASES[i].f(); return bad; }
