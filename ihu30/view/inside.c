/* inside.c - a second screen for CarPlay on an IHU 3.0: the iPhone's map for the driver display. This file's code does not run in Lysview: map.c
 * copies it into the unit's DiPO.exe. What the iPhone sends goes into a ring in this memory, from where map.c takes it.
 *
 * From Lysview 2 for the IHU 3.2, by Zephyre195 (GNU General Public License version 2), with the places of a 3.0's DipoClient.dll.
 *
 * An iPhone draws a map of its own for a car's instrument cluster, whatever is open on the middle screen, if the car names a second screen in
 * its answer to /info. It then asks (SETUP) for a stream of type 111 beside the main one, 110. The unit's DipoClient.dll knows 110 only, and
 * leaves 111 unanswered. It keeps a pointer to a function in its server, and two in each session, which it calls on the way:
 *
 *   inside_session:  an iPhone has connected: the session's pointers are set
 *   inside_info:     while it puts the answer to /info together, for its last entry: the second screen is added
 *   inside_setup:    just before it answers a SETUP: the answer for 111 is added, with a port, at which the reader waits for the stream
 *
 * No code of the unit is changed. The stream's key and its decryption are the library's own functions.
 *
 * Rules here: no variable, no text and no function from outside this file, as nothing of Lysview is there. All that is needed is in `inside`.
 * map.c checks that the library is the one whose places these are. */
#include "inside.h"

#define HERE __attribute__((section(".text$in_m"), used))
#define LIB(at) (p->lib + (at))
#define FN(type, at) ((type)(at))
#define MEM(at) (*(volatile u32 *)(at))
typedef u32 (*f0)(void); typedef u32 (*f1)(u32); typedef u32 (*f2)(u32, u32); typedef u32 (*f3)(u32, u32, u32); typedef u32 (*f4)(u32, u32, u32, u32);
typedef u64 (*g3)(u32, u32, u32); typedef u32 (*f5)(u32, u32, u32, u32, u32); typedef u32 (*f6)(u32, u32, u32, u32, u32, u32); typedef u32 (*f7)(u32, u32, u32, u32, u32, u32, u32);

/* the library's words, as it keeps them, and its functions */
enum { K_TYPE = 0x440D0, K_UUID = 0x44200, K_DISPLAYS = 0x442C4, K_FEATURES = 0x44984, K_STREAMS = 0x4470C, K_PORT = 0x45C18, K_ID = 0x461A8,
  K_HEIGHT = 0x46518, K_WIDTH = 0x46530, K_HIGH = 0x46544, K_WIDE = 0x4655C, K_FPS = 0x46574 };
enum { DICT_NEW = 0x123D4, DICT_KEYS = 0x471A0, DICT_VALUES = 0x471B8, DICT_GET = 0x12420, DICT_SET = 0x12444, DICT_TYPE = 0x123D0, DICT_TYPED = 0x1A5E4, DICT_NUMBER = 0x1A564, DICT_SET_NUMBER = 0x1A59C,
  LIST_NEW = 0x1210C, LIST_VALUES = 0x47178, LIST_ADD = 0x1217C, LIST_COUNT = 0x12134, LIST_TYPE = 0x120E4, LIST_TYPED = 0x1A2BC, TEXT_NEW = 0x125A4, RELEASE = 0x120B4,
  ADD_STREAM = 0x7214, LISTEN = 0x29FC0, KEY_OLD = 0xE278, AES_BEGIN = 0x1E5A4, AES_RUN = 0x1E138, AES_END = 0x1E390 };
enum { S_COPY = 0x28, S_SETUP = 0x40, S_FAMILY = 0x50, S_KEY = 0xD4 };      /* of a session: the functions called for "modes" and before an answer; the network's kind; its key */
enum { ON_SESSION = 0x3F704, ON_COPY = 0x3D08C, ON_SETUP = 0x3D534 };       /* where those pointers lead */
enum { NO_SOCKET = -1, MAP_STREAM = 111, OP_PICTURE = 0, OP_SETTINGS = 1, UTF8 = 0x08000100 };
#define FIONBIO 0x8004667Eu

/* Where the library calls: r0 to r11 and lr are kept, the C function gets them and says where to go on. 0: back, with r0 as it has set it. */
#define HOOK(name, does) \
  __attribute__((naked, section(".text$in_m"), used)) void name(void) { \
    __asm__("push {r0-r11, lr}\n mov r4, sp\n bic r5, r4, #7\n mov sp, r5\n mov r1, r4\n mov r0, r12\n bl " #does "\n mov sp, r4\n mov r12, r0\n cbz r0, 1f\n pop {r0-r11, lr}\n bx r12\n 1: pop {r0-r11, pc}\n"); }

__attribute__((naked, section(".text$in_a"), used)) void inside_begin(void) { __asm__("bx lr\n"); }      /* the linker sorts by what is behind the $ */
__attribute__((naked, section(".text$in_z"), used)) void inside_end(void) { __asm__("bx lr\n"); }

/* ---- the library's things ---- */
HERE static u32 dictionary(inside *p) { return FN(f4, LIB(DICT_NEW))(0, 0, LIB(DICT_KEYS), LIB(DICT_VALUES)); }
HERE static u32 text(inside *p, const char *s) { return FN(f3, LIB(TEXT_NEW))(0, (u32)s, UTF8); }
HERE static void drop(inside *p, u32 thing) { if (thing) FN(f1, LIB(RELEASE))(thing); }
HERE static void number(inside *p, u32 dict, u32 key, u32 v) { FN(f4, LIB(DICT_SET_NUMBER))(dict, LIB(key), v, 0); }
HERE static void word(inside *p, u32 dict, u32 key, const char *s)
{
  u32 t = text(p, s);
  if (t) FN(f3, LIB(DICT_SET))(dict, key, t);
  drop(p, t);
}
HERE static void number_as(inside *p, u32 dict, const char *name, u32 v)      /* under a word that the library does not have */
{
  u32 key = text(p, name);
  if (key) FN(f4, LIB(DICT_SET_NUMBER))(dict, key, v, 0);
  drop(p, key);
}
HERE static u32 area(inside *p, u32 x, u32 y, u32 w, u32 h)
{
  u32 d = dictionary(p);
  if (d) { number_as(p, d, p->key_x, x); number_as(p, d, p->key_y, y); number(p, d, K_WIDTH, w); number(p, d, K_HEIGHT, h); }
  return d;
}
HERE static int areas(inside *p, u32 screen)           /* the iPhone puts the turn card and the middle of the map into the safe area */
{
  u32 whole = area(p, 0, 0, p->width, p->height), safe = area(p, p->safe[0], p->safe[1], p->safe[2], p->safe[3]);
  u32 list = FN(f3, LIB(LIST_NEW))(0, 0, LIB(LIST_VALUES)), key = text(p, p->areas), key_safe = text(p, p->key_safe);
  int ok = whole && safe && list && key && key_safe;
  if (ok) {                                            /* all or nothing: with half of it an iPhone does not stay */
    FN(f3, LIB(DICT_SET))(whole, key_safe, safe); FN(f2, LIB(LIST_ADD))(list, whole); FN(f3, LIB(DICT_SET))(screen, key, list);
    number_as(p, screen, p->key_first, 0);
  }
  drop(p, key_safe); drop(p, key); drop(p, list); drop(p, safe); drop(p, whole);
  return ok;
}
HERE static void features(inside *p, u32 dict, const char *name)      /* the list ["altScreen", "viewAreas"] under that name, unless there is something already */
{
  u32 key = text(p, name);
  if (key && !FN(f2, LIB(DICT_GET))(dict, key)) {
    u32 list = FN(f3, LIB(LIST_NEW))(0, 0, LIB(LIST_VALUES)), t = text(p, p->alt), t2 = text(p, p->areas);
    if (list && t && t2) { FN(f2, LIB(LIST_ADD))(list, t); FN(f2, LIB(LIST_ADD))(list, t2); FN(f3, LIB(DICT_SET))(dict, key, list); }
    drop(p, t2); drop(p, t); drop(p, list);
  }
  drop(p, key);
}
HERE static u32 a_list(inside *p, u32 dict, u32 key)
{
  int e = 0;
  u32 list = dict ? FN(f4, LIB(DICT_TYPED))(dict, LIB(key), FN(f0, LIB(LIST_TYPE))(), (u32)&e) : 0;
  return e ? 0 : list;
}

/* sessionCreated(server, session, client): the library's client fills in the session's functions, and two of them are changed */
HERE u32 inside_on_session(inside *p, u32 *r)
{
  u32 x = r[1];
  r[0] = FN(f4, LIB(ON_SESSION))(r[0], x, r[2], r[3]);
  if (!p->on) return 0;
  if (!p->left) { p->untold++; return 0; }
  if (!x || MEM(x + S_COPY) != LIB(ON_COPY) || MEM(x + S_SETUP) != LIB(ON_SETUP)) { p->error = 1; return 0; }
  p->left--;
  p->armed = x;
  MEM(x + S_COPY) = (u32)p->thunk[HOOK_INFO]; MEM(x + S_SETUP) = (u32)p->thunk[HOOK_SETUP];
  p->sessions++;
  return 0;
}

/* copyProperty(session, name, qualifier, error, client): asked for "modes", late in /info. The answer so far is in the r5 of the function that makes it,
 * which the function between has kept: 12 bytes, then r4 to r8 and lr */
HERE u32 inside_on_info(inside *p, u32 *r)
{
  u32 go_on = LIB(ON_COPY), *kept = r + 13 + 12 / 4;
  if (!p->on || p->armed != r[0] || r[12] != LIB(0x1C5C) || kept[5] != LIB(0x4E4C)) return go_on;
  u32 answer = kept[1], screens = a_list(p, answer, K_DISPLAYS), d = screens ? dictionary(p) : 0;
  if (!d) { p->error = 2; return go_on; }
  number(p, d, K_FEATURES, 0); number(p, d, K_FPS, p->fps);
  number(p, d, K_WIDTH, p->width); number(p, d, K_HEIGHT, p->height); number(p, d, K_WIDE, p->wide_mm); number(p, d, K_HIGH, p->high_mm);
  word(p, d, LIB(K_UUID), p->id);
  u32 key = text(p, p->key_url);
  if (key) word(p, d, key, p->url);
  drop(p, key);
  if (areas(p, d)) {
    FN(f2, LIB(LIST_ADD))(screens, d);
    features(p, answer, p->key_extended);
    p->infos++;
  } else p->error = 3;
  drop(p, d);
  return go_on;
}

/* ---- the stream: 128 bytes with the length, the kind at 4, then the data. Only pictures are encrypted. ---- */
HERE static int all(inside *p, u8 *to, u32 n)
{
  while (n) {
    int k = (int)FN(f4, p->does[DO_RECV])(p->conn, (u32)to, n, 0);
    if (k <= 0) return 0;
    to += k; n -= (u32)k;
  }
  return 1;
}
HERE static void shut(inside *p, volatile u32 *socket)  /* the reader and the next connection may both want to: each socket is closed once, as its number may belong to another one by then */
{
  u32 s = __sync_lock_test_and_set(socket, (u32)NO_SOCKET);
  if (s != (u32)NO_SOCKET) FN(f1, p->does[DO_CLOSESOCKET])(s);
}
HERE static int more(inside *p)                         /* waits for the next one. A closed socket ends the waiting */
{
  for (;;) {
    u32 set[2] = { 1, p->conn }, time[2] = { 0, 200000 };
    if (FN(f5, p->does[DO_SELECT])(0, (u32)set, 0, 0, (u32)time)) return all(p, p->head, 128);
  }
}
HERE static int readable(const u8 *a, u32 n)            /* pieces of H.264, each with its length in front, that fill it exactly: the key was the right one */
{
  u32 at = 0;
  while (n - at >= 5) {
    u32 l = (u32)a[at] << 24 | (u32)a[at + 1] << 16 | (u32)a[at + 2] << 8 | a[at + 3];
    if (!l || l > n - at - 4 || a[at + 4] & 0x80) return 0;
    at += 4 + l;
  }
  return at == n && n;
}

HERE static void into_ring(inside *p, u32 at, const u8 *from, u32 n)      /* n: a multiple of 4 */
{
  for (u32 i = 0; i < n; i += 4) *(volatile u32 *)(void *)(p->ring + ((at + i) & (INSIDE_RING - 1))) = *(const u32 *)(const void *)(from + i);
}

HERE u32 inside_reader(inside *p)
{
  u32 no = 0, good = 0;
  FN(f3, p->does[DO_IOCTL])(p->listener, FIONBIO, (u32)&no);      /* the library makes it one that does not wait */
  p->conn = FN(f3, p->does[DO_ACCEPT])(p->listener, 0, 0);
  shut(p, &p->listener);
  if (p->conn == (u32)NO_SOCKET) { p->ended++; return 0; }
  FN(f3, p->does[DO_IOCTL])(p->conn, FIONBIO, (u32)&no);
  p->start = p->put;
  __sync_synchronize();
  p->came++;
  while (more(p)) {
    u32 n = *(u32 *)(void *)p->head, kind = p->head[4], whole = (n + 3) & ~3u, at = p->put, head[2];
    if (n > INSIDE_IN || !all(p, p->in, n)) { p->error = 11; break; }
    if (kind != OP_PICTURE && kind != OP_SETTINGS) continue;
    if (kind == OP_PICTURE && n) {
      if (FN(f4, LIB(AES_RUN))((u32)p->aes, (u32)p->in, n, (u32)p->in)) { p->error = 12; break; }
      p->pictures++;
      if (readable(p->in, n)) { p->good++; if (++good == LASTS) { p->left = SESSIONS; p->untold = 0; } }      /* it stays with it. Not from the first one on: an iPhone that sends one and then ends CarPlay would be told again for ever */
    }
    head[0] = n; head[1] = kind;
    into_ring(p, at, (const u8 *)head, 8); into_ring(p, at + 8, p->in, whole);
    __sync_synchronize();
    p->put = at + 8 + whole;
  }
  shut(p, &p->conn);
  p->ended++;
  return 0;
}

HERE static int still_reading(inside *p)               /* the reader before this one: its sockets are closed, so it ends */
{
  if (!p->thread) return 0;
  shut(p, &p->listener); shut(p, &p->conn);
  if (FN(f2, p->does[DO_WAIT])(p->thread, 2000)) return 1;
  FN(f1, p->does[DO_CLOSE])(p->thread);
  p->thread = 0;
  return 0;
}

HERE static u32 open_stream(inside *p, u32 session, u32 stream)      /* gives 0, or where it failed */
{
  int e = 0;
  u32 port = 0;
  u64 id = FN(g3, LIB(DICT_NUMBER))(stream, LIB(K_ID), (u32)&e);
  if (e || !id) return 4;
  if (still_reading(p)) return 5;
  FN(f1, LIB(AES_END))((u32)p->aes);                   /* of the stream before; of none it does nothing */
  FN(f6, LIB(KEY_OLD))(session + S_KEY, 16, (u32)id, (u32)(id >> 32), (u32)p->key, (u32)p->iv);
  if (FN(f3, LIB(AES_BEGIN))((u32)p->aes, (u32)p->key, (u32)p->iv)) return 6;
  p->conn = p->listener = (u32)NO_SOCKET;
  if (FN(f7, LIB(LISTEN))(*(volatile u16 *)(session + S_FAMILY), 1, 6, 0, (u32)&port, (u32)(-176 * 1024), (u32)&p->listener)) return 7;
  p->port = port;
  p->thread = FN(f6, p->does[DO_THREAD])(0, 32768, p->reader, (u32)p, 0, 0);
  if (!p->thread) { shut(p, &p->listener); return 8; }
  return 0;
}

/* The function called before a SETUP is answered. The one that calls it has 0x88 bytes, with the request at 0x38, then r4 to r11 and lr; the answer is
 * where its own caller wants it, at sp + 0x10 there */
HERE u32 inside_on_setup(inside *p, u32 *r)
{
  u32 go_on = LIB(ON_SETUP), *frame = r + 13, *kept = frame + 0x88 / 4, *above = kept + 9;
  if (!p->on || p->armed != r[0]) return go_on;
  if (r[12] != LIB(0xBFEC) || kept[8] != LIB(0x11510)) { p->error = 9; return go_on; }
  u32 request = frame[0x38 / 4], answer = above[0x10 / 4], streams = a_list(p, request, K_STREAMS);
  u32 n = streams ? FN(f1, LIB(LIST_COUNT))(streams) : 0;
  p->setups++;
  if (!answer) { p->error = 10; return go_on; }
  if (!streams) features(p, answer, p->key_enabled);
  for (u32 i = 0; i < n; i++) {
    int e = 0;
    u32 stream = FN(f4, LIB(LIST_TYPED))(streams, i, FN(f0, LIB(DICT_TYPE))(), (u32)&e);
    if (e || !stream || (u32)FN(g3, LIB(DICT_NUMBER))(stream, LIB(K_TYPE), (u32)&e) != MAP_STREAM) continue;
    p->asked++;
    u32 bad = open_stream(p, r[0], stream);
    if (bad) { p->error = bad; continue; }
    u32 d = dictionary(p);
    if (!d) continue;
    number(p, d, K_TYPE, MAP_STREAM); number(p, d, K_PORT, p->port);
    FN(f2, LIB(ADD_STREAM))(answer, d);
    drop(p, d);
  }
  return go_on;
}

HOOK(inside_session, inside_on_session)
HOOK(inside_info, inside_on_info)
HOOK(inside_setup, inside_on_setup)
