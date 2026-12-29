/* inside_test.c - ../view/inside.c, the code that runs in the car's DiPO.exe, with a made-up library of its. The library's things are counted: what is
 * made has to be let go, also when the library refuses something half way. */
#include "stand.h"
#include "../view/inside.c"

enum { NOTHING, DICT, LIST, TEXT, MOST_THINGS = 400, MOST_IN = 24 };
typedef struct { int kind, refs, n; u32 key[MOST_IN], value[MOST_IN]; char text[100]; } thing;
static thing *things;
static int made, refuse = -1, sent, sockets_closed, started, accept_fails;
#define T(at) ((thing *)(at))
static inside *it;
static int is_thing(u32 v) { return v >= (u32)things && v < (u32)(things + MOST_THINGS); }
static u32 make(int kind) { if (refuse >= 0 && made++ == refuse) return 0; for (int i = 0; i < MOST_THINGS; i++) if (!things[i].refs) { memset(things + i, 0, sizeof *things); things[i].kind = kind; things[i].refs = 1; return (u32)(things + i); } __builtin_trap(); }
static void hold(u32 v) { if (is_thing(v)) T(v)->refs++; }
static u32 release(u32 v) { CHECK(is_thing(v) && T(v)->refs > 0, "let go twice: %x", v); if (is_thing(v) && !--T(v)->refs) for (int i = 0; i < T(v)->n; i++) { if (is_thing(T(v)->key[i])) release(T(v)->key[i]); if (is_thing(T(v)->value[i])) release(T(v)->value[i]); } return 0; }
static int alive(void) { int n = 0; for (int i = 0; i < MOST_THINGS; i++) n += things[i].refs != 0; return n; }
static int same(u32 a, u32 b) { return a == b || (is_thing(a) && is_thing(b) && str_eq(T(a)->text, T(b)->text)); }
static u32 dict_new(u32 a, u32 b, u32 c, u32 d) { (void)a; (void)b; (void)c; (void)d; return make(DICT); }
static u32 list_new(u32 a, u32 b, u32 c) { (void)a; (void)b; (void)c; return make(LIST); }
static u32 text_new(u32 a, u32 s, u32 how) { (void)a; (void)how; u32 t = make(TEXT); if (t) fmt(T(t)->text, 100, "%s", (const char *)s); return t; }
static u32 dict_get(u32 d, u32 k) { CHECK(T(d)->kind == DICT); for (int i = 0; i < T(d)->n; i++) if (same(T(d)->key[i], k)) return T(d)->value[i]; return 0; }
static u32 dict_set(u32 d, u32 k, u32 v) { CHECK(is_thing(d) && T(d)->kind == DICT && k && v && T(d)->n < MOST_IN); hold(k); hold(v); T(d)->key[T(d)->n] = k; T(d)->value[T(d)->n++] = v; return 0; }
static u32 set_number(u32 d, u32 k, u32 v, u32 z) { (void)z; CHECK(is_thing(d) && T(d)->kind == DICT && k); hold(k); T(d)->key[T(d)->n] = k; T(d)->value[T(d)->n++] = v; return 0; }
static u32 list_add(u32 l, u32 v) { CHECK(is_thing(l) && T(l)->kind == LIST && v); hold(v); T(l)->value[T(l)->n++] = v; return 0; }
static u32 add_stream(u32 answer, u32 d) { u32 l = dict_get(answer, it->lib + K_STREAMS); if (!l) { l = make(LIST); if (!l) return 1; dict_set(answer, it->lib + K_STREAMS, l); release(l); } return list_add(l, d); }
static u32 list_count(u32 l) { return (u32)T(l)->n; }
static u32 type(void) { return 1; }
static u32 dict_typed(u32 d, u32 k, u32 t, u32 e) { u32 v = dict_get(d, k); (void)t; *(int *)e = v ? 0 : -1; return v; }
static u32 list_typed(u32 l, u32 i, u32 t, u32 e) { (void)t; *(int *)e = 0; return T(l)->value[i]; }
static u64 dict_number(u32 d, u32 k, u32 e) { u32 v = dict_get(d, k); *(int *)e = v ? 0 : -1; return v; }
static u32 key_new(u32 a, u32 b, u32 c, u32 d, u32 e, u32 n, u32 to) { (void)a; (void)b; (void)c; (void)d; (void)e; memset((void *)to, 7, n); return 0; }
static u32 key_old(u32 a, u32 n, u32 b, u32 c, u32 to, u32 iv) { (void)a; (void)n; (void)b; (void)c; (void)to; (void)iv; return 0; }
static u32 aes3(u32 a, u32 b, u32 c) { (void)a; (void)b; (void)c; return 0; }
static u32 aes4(u32 a, u32 b, u32 n, u32 to) { (void)a; (void)b; (void)n; (void)to; return 0; }
static u32 aes1(u32 a) { (void)a; return 0; }
static int wrong_seal;
static u32 cha_run(u32 a, u32 from, u32 n, u32 to) { (void)a; CHECK(from == to); return n; }
static u32 cha_end(u32 a, u32 to, u32 seal, u32 e) { (void)a; (void)to; (void)seal; *(int *)e = wrong_seal; return 0; }
static u32 listen_at(u32 f, u32 a, u32 b, u32 c, u32 port, u32 room, u32 sock) { (void)f; (void)a; (void)b; (void)c; (void)room; *(u32 *)port = 7100; *(u32 *)sock = 55; return 0; }
static u32 command(u32 s, u32 d, u32 a, u32 b) { (void)s; (void)a; (void)b; sent++; CHECK(dict_get(d, it->lib + K_PARAMS), "a command without its params"); return 0; }
static u32 session_is(u32 a, u32 b, u32 c, u32 d) { (void)a; (void)c; (void)d; MEM(b + S_SETUP) = it->lib + 0x74E2C; return 0; }
static const struct { u32 at; void *f; } LIBRARY[] = { { DICT_NEW, dict_new }, { DICT_GET, dict_get }, { DICT_SET, dict_set }, { DICT_TYPE, type }, { DICT_TYPED, dict_typed }, { DICT_NUMBER, dict_number }, { DICT_SET_NUMBER, set_number }, { LIST_NEW, list_new },
  { LIST_ADD, list_add }, { LIST_COUNT, list_count }, { LIST_TYPE, type }, { LIST_TYPED, list_typed }, { TEXT_NEW, text_new }, { RELEASE, release }, { ADD_STREAM, add_stream }, { LISTEN, listen_at }, { KEY_OLD, key_old }, { KEY_NEW, key_new }, { AES_BEGIN, aes3 },
  { AES_RUN, aes4 }, { AES_END, aes1 }, { CHACHA_BEGIN, aes3 }, { CHACHA_ALSO, aes3 }, { CHACHA_RUN, cha_run }, { CHACHA_END, cha_end }, { SEND_COMMAND, command }, { 0x7956C, session_is } };
__attribute__((export_name("library"))) u32 library(u32 k, int what) { return k >= sizeof LIBRARY / sizeof *LIBRARY ? 0 : what ? (u32)LIBRARY[k].f : LIBRARY[k].at; }

/* the sockets */
static u8 *line; static u32 line_n, line_at;
static u32 s_thread(u32 a, u32 b, u32 f, u32 p, u32 c, u32 d) { (void)a; (void)b; (void)f; (void)p; (void)c; (void)d; started++; return 77; }
static u32 s_wait(u32 h, u32 ms) { (void)h; (void)ms; return 0; }
static u32 s_close(u32 h) { (void)h; return 1; }
static u32 s_accept(u32 s, u32 a, u32 b) { (void)s; (void)a; (void)b; return accept_fails ? ~0u : 66; }
static u32 s_recv(u32 s, u32 to, u32 n, u32 f) { (void)s; (void)f; u32 k = 1 + any(n); if (k > line_n - line_at) k = line_n - line_at; memcpy((void *)to, line + line_at, k); line_at += k; return k; }
static u32 s_end(u32 s) { CHECK(s != ~0u); sockets_closed++; return 0; }
static u32 s_ioctl(u32 s, u32 what, u32 v) { (void)s; (void)what; (void)v; return 0; }
static u32 s_select(u32 a, u32 b, u32 c, u32 d, u32 t) { (void)a; (void)b; (void)c; (void)d; (void)t; return 1; }
static void unit(void)
{
  things = ihu_alloc(sizeof(thing) * MOST_THINGS); it = ihu_alloc(sizeof *it); line = ihu_alloc(8 << 20);
  it->room = ihu_alloc(INSIDE_ROOM); it->ring = ihu_alloc(INSIDE_RING); it->on = 1;
  it->width = 640; it->height = 384; it->wide_mm = 115; it->high_mm = 69; it->fps = 30; it->safe[0] = 96; it->safe[1] = 16; it->safe[2] = 448; it->safe[3] = 352;
  void *does[DOES] = { s_thread, s_wait, s_close, s_accept, s_recv, s_end, s_ioctl, s_select };
  for (int i = 0; i < DOES; i++) it->does[i] = (u32)does[i];
  fmt(it->key_url, 12, "initialURL"); fmt(it->key_features, 20, "enabledFeatures"); fmt(it->alt, 12, "altScreen"); fmt(it->areas, 12, "viewAreas"); fmt(it->key_first, 16, "initialViewArea"); fmt(it->key_safe, 12, "safeArea");
  fmt(it->key_x, 16, "originXPixels"); fmt(it->key_y, 16, "originYPixels"); fmt(it->show, 8, "showUI"); fmt(it->id, 40, "b8"); fmt(it->url, 96, "maps:/car/instrumentcluster");
  it->listener = it->conn = ~0u;
}
static u32 r[13 + 35 + 9 + 8], session[0x400 / 4];
static u32 named(u32 d, const char *key) { for (int i = 0; i < T(d)->n; i++) if (is_thing(T(d)->key[i]) && str_eq(T(T(d)->key[i])->text, key)) return T(d)->value[i]; return 0; }
static u32 info(u32 *screens) { u32 answer = make(DICT); *screens = make(LIST); dict_set(answer, K_DISPLAYS, *screens); release(*screens); r[1] = K_VEHICLE; r[13 + 22 + 1] = answer; r[13 + 22 + 8] = 0x7594; return answer; }
static void info_added(void)
{
  u32 screens, answer = info(&screens);
  CHECK(inside_on_info(it, r) == 0x74540);
  CHECK(T(screens)->n == 1 && it->infos == 1 && !it->error);
  u32 d = T(screens)->value[0], a = named(d, "viewAreas");
  CHECK(dict_get(d, K_WIDTH) == 640 && dict_get(d, K_HEIGHT) == 384 && dict_get(d, K_FPS) == 30); CHECK(a && T(a)->n == 1 && named(T(a)->value[0], "safeArea"));
  CHECK(str_eq(T(named(d, "initialURL"))->text, it->url));
  release(answer); CHECK(!alive(), "%d things are left", alive());
}
static void info_left_alone(void)
{
  u32 screens, answer = info(&screens);
  it->on = 0; inside_on_info(it, r); CHECK(!T(screens)->n && !it->infos); it->on = 1;
  r[1] = K_TYPE; inside_on_info(it, r); CHECK(!T(screens)->n); r[1] = K_VEHICLE;
  r[13 + 22 + 8] = 0x7598; CHECK(inside_on_info(it, r) == 0x74540); CHECK(!T(screens)->n && T(answer)->n == 1, "another caller's answer was changed");
}
static void info_refused(void)                         /* the library has no memory for the k-th thing: all of the screen is there or none */
{
  for (int k = 0; k < 40; k++) {
    u32 screens;
    refuse = -1;
    u32 answer = info(&screens);
    made = 0; refuse = k;
    CHECK(inside_on_info(it, r) == 0x74540);
    if (T(screens)->n) CHECK(named(T(screens)->value[0], "viewAreas"), "half a screen, refused at %d", k);
    release(answer); CHECK(!alive(), "refused at %d: %d things are left", k, alive());
    refuse = -1;
  }
}
static u32 request, answer_is;
static void setup(int with_map)
{
  request = make(DICT); answer_is = make(DICT);
  u32 l = make(LIST), d = make(DICT);
  set_number(d, K_TYPE, 110, 0); list_add(l, d); release(d);
  if (with_map) { d = make(DICT); set_number(d, K_TYPE, 111, 0); set_number(d, K_ID, 9, 0); list_add(l, d); release(d); }
  dict_set(request, K_STREAMS, l); release(l);
  memset(r, 0, sizeof r); r[0] = (u32)session; r[9] = request; r[12] = 0x1622C; r[13 + 35 + 8] = 0x8080; r[13 + 35 + 9 + 4] = answer_is;
}
static void setup_map(void) { session[S_PAIRED / 4] = 1; setup(1); CHECK(inside_on_setup(it, r) == 0x74E2C); u32 l = dict_get(answer_is, K_STREAMS); CHECK(l && T(l)->n == 1 && dict_get(T(l)->value[0], K_TYPE) == 111 && dict_get(T(l)->value[0], K_PORT) == 7100); CHECK(started == 1 && it->sealed == 2 && it->asked == 1); release(request); release(answer_is); CHECK(!alive()); }
static void setup_main_only(void) { setup(0); inside_on_setup(it, r); CHECK(!T(answer_is)->n && !started && !it->asked); }
static void setup_off(void) { it->on = 0; setup(1); CHECK(inside_on_setup(it, r) == 0x74E2C); CHECK(!T(answer_is)->n && !started); }
static void setup_other_caller(void) { setup(1); r[12] ^= 4; CHECK(inside_on_setup(it, r) == 0x74E2C); CHECK(!T(answer_is)->n && !started && it->error == 9); }
static void session_led(void) { r[0] = 1; r[1] = (u32)session; inside_on_session(it, r); CHECK(session[S_SETUP / 4] == (u32)it->thunk[HOOK_SETUP] && it->sessions == 1); }
static void line_up(const u8 *p, u32 n, u32 kind, u32 says) { memset(line + line_n, 0, 128); memcpy(line + line_n, &says, 4); line[line_n + 4] = (u8)kind; line_n += 128; memcpy(line + line_n, p, n); line_n += n; }
static void reads(void)
{
  static u8 b[60000]; u32 begun;
  it->sealed = 2; it->listener = 55;
  for (int i = 0; i < 100; i++) { u32 n = 1 + any(50000); for (u32 k = 0; k < n; k++) b[k] = (u8)any(0); line_up(b, n + 16, i ? 0 : 1, i ? n + 16 : n); if (!i) line_n -= 16; }
  begun = it->put = it->start = 0xFFFF0000u;                   /* its count goes over the end of 32 bits */
  inside_reader(it);
  CHECK(it->came == 1 && it->ended == 1 && !it->bad, "%u %u %u", it->came, it->ended, it->bad); CHECK(sent == 1, "showUI %d times", sent); CHECK(it->conn == ~0u && it->listener == ~0u && sockets_closed == 2);
  CHECK(it->start == begun && it->put - begun > INSIDE_RING);
  CHECK(!alive());
}
static void reads_last(void)                           /* the last ones in the ring are what was sent */
{
  static u8 b[3000];
  it->sealed = 2; it->listener = 55;
  u32 at = it->put = it->start = INSIDE_RING - 1000;    /* over the ring's end */
  for (int i = 0; i < 20; i++) { memset(b, i + 1, 2000 + (u32)i); line_up(b, 2016 + (u32)i, 0, 2016 + (u32)i); }
  inside_reader(it);
  for (int i = 0; i < 20; i++) {
    u32 n = *(u32 *)(void *)(it->ring + (at & (INSIDE_RING - 1)));
    CHECK(n == 2000u + (u32)i, "%u", n); CHECK(it->ring[(at + 8) & (INSIDE_RING - 1)] == i + 1 && it->ring[(at + 8 + n - 1) & (INSIDE_RING - 1)] == i + 1);
    at += 8 + ((n + 3) & ~3u);
  }
  CHECK(at == it->put);
}
static void never_came(void) { accept_fails = 1; it->listener = 55; inside_reader(it); CHECK(it->came == it->ended, "came %u, ended %u: map.c takes that for a stream", it->came, it->ended); CHECK(it->listener == ~0u && it->conn == ~0u); }
static void too_large(void) { u8 b[64] = { 0 }; it->sealed = 2; it->listener = 55; line_up(b, 64, 0, INSIDE_ROOM + 1); inside_reader(it); CHECK(it->ended == 1 && !it->put); }
static void bad_seal(void) { u8 b[64] = { 0 }; wrong_seal = 1; it->sealed = 2; it->listener = 55; line_up(b, 64, 0, 64); line_up(b, 64, 0, 64); inside_reader(it); CHECK(it->bad == 1 && it->ended == 1 && !it->put); }
static void rubbish(void)
{
  for (int i = 0; i < 300; i++) {
    line_n = line_at = 0; it->listener = 55; it->sealed = any(3);
    for (int k = 0; k < 6; k++) { static u8 b[2000]; u32 n = any(1500); for (u32 m = 0; m < n; m++) b[m] = (u8)any(0); line_up(b, n, any(4), any(5) ? n : any(0)); }
    inside_reader(it);
  }
  CHECK(it->came == it->ended && it->came == 300); CHECK(!alive(), "%d", alive());
}
typedef void (*fn)(void);
static const struct { const char *name; fn f; } CASES[] = { { "info_added", info_added }, { "info_left_alone", info_left_alone }, { "info_refused", info_refused }, { "setup_map", setup_map }, { "setup_main_only", setup_main_only }, { "setup_off", setup_off },
  { "setup_other_caller", setup_other_caller }, { "session_led", session_led }, { "reads", reads }, { "reads_last", reads_last }, { "never_came", never_came }, { "too_large", too_large }, { "bad_seal", bad_seal }, { "rubbish", rubbish } };
__attribute__((export_name("count"))) int cases(void) { return sizeof CASES / sizeof *CASES; }
__attribute__((export_name("test"))) int test(int i) { unit(); tell_js("inside: %s", CASES[i].name); CASES[i].f(); return bad; }
