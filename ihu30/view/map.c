/* map.c - the iPhone's map on the driver display of an IHU 3.0.
 *
 *   inside.c, in DiPO.exe: the iPhone's stream -> its ring -> [carplay.c's thread]: map_beat -> a ring of the same kind here
 *     -> [the map's thread]: h264/ -> convert.c -> dim.c -> the driver display
 *
 * From Lysview 2 for the IHU 3.2, by Zephyre195 (GNU General Public License version 2), changed for the 3.0. See inside.c for how the iPhone is asked.
 *
 * Off until it is turned on in the settings. In DiPO.exe it is in memory only, and gone when the unit restarts; Lysview then puts it in again if the file
 * data\map-on is there. A digit in it counts what went badly since a map last stayed for 20 seconds; from GIVE_UP on nothing is done without somebody's
 * help, so CarPlay cannot break anew with every start of the car. Before anything is written, the whole code of
 * DipoClient.dll is compared with that of the 3.0 it was read out of. DiPO.exe keeps it when Lysview ends, as the unit may end Lysview when the iPhone
 * connects; the next start finds it there. When SESSIONS iPhones have connected and none has sent a map, no more of them hear of the second screen: if
 * one does not stay with it, CarPlay comes back without anybody's help.
 *
 * The iPhone sends one key picture for each connection. Asked for another, it sends one of the middle screen (seen on a 3.2). So every picture is
 * decoded, also those that come too late to be drawn, and when one is lost there is no map until the iPhone connects again. */
#include "unit.h"
#include "inside.h"
#include "h264.h"
#include "../h264/h264.h"

volatile int map_state;
static volatile int on, changed;                       /* from the page */
static int again;                                      /* it was on before the unit restarted */
static u32 new_at;                                     /* when it was turned on: not known yet whether that goes well. 0: that is settled */
static int bad = -1;                                   /* the digit in data\map-on; -1: it is off, and there is no file */
static volatile int stayed;                            /* a map was on the display for WELL_MS */
enum { WELL_MS = 20000, HURT = 3, GIVE_UP = 6 };       /* a start counts HURT, and 1 when Lysview lived through it or ended in order: two crashes in a row, or six starts without an iPhone */
enum { MAP_W = 640, MAP_H = 384, MAP_TOP = 40, SAFE_X = 96, SAFE_Y = 16, SAFE_W = 448, SAFE_H = 352 };      /* as on a 3.2: 384 of the display's 480 rows can be seen, and above them it has a line of text of its own */
enum { UI_AT = 0x3B644, CLIENT_AT = 0x5A0D4, SERVER_COPY = 0x1C, SERVER_SESSION = 0x24, SESSION_COPY = 0x28, COPY_AT = 0x3C8E0, SESSION_AT = 0x3F704 };      /* in the library: dipo_command_request_ui, and -> its client -> its server, with two pointers, and to what they point; the client's session has one at SESSION_COPY */
enum { LIB_BYTES = 0x61000, TEXT = 0x1000, TEXT_BYTES = 0x42800 };
#define TEXT_SUM 0x37C500CFu

static u32 there, lib, its_ring;                                 /* where our memory is in DiPO.exe, and its library */
#define AT(what) (there + (u32)__builtin_offsetof(inside, what))

static HANDLE open_file(const wchar_t *name, DWORD how, DWORD make)
{
  wchar_t path[300];                                   /* two threads come here */
  wsprintfW(path, L"%s%s", g_data, name);
  return CreateFileW(path, how, FILE_SHARE_READ, 0, make, FILE_ATTRIBUTE_NORMAL, 0);
}
static int marked(const wchar_t *name) { HANDLE h = open_file(name, GENERIC_READ, OPEN_EXISTING); if (h == INVALID_HANDLE_VALUE) return 0; CloseHandle(h); return 1; }
static void mark(const wchar_t *name, int there)       /* a file that says something by being there */
{
  wchar_t path[300];
  if (!there) { wsprintfW(path, L"%s%s", g_data, name); DeleteFileW(path); return; }
  HANDLE h = open_file(name, GENERIC_WRITE, CREATE_ALWAYS);
  if (h != INVALID_HANDLE_VALUE) { FlushFileBuffers(h); CloseHandle(h); }
}
static void keep(int n)                                /* on the disk before anything is done */
{
  bad = n > 9 ? 9 : n;
  if (n < 0) { mark(L"map-on", 0); return; }
  char c = (char)('0' + bad);
  DWORD put = 0;
  HANDLE h = open_file(L"map-on", GENERIC_WRITE, CREATE_ALWAYS);
  if (h == INVALID_HANDLE_VALUE || !WriteFile(h, &c, 1, &put, 0) || !FlushFileBuffers(h)) LOGE("[map] cannot be kept, error %u", GetLastError());
  if (h != INVALID_HANDLE_VALUE) CloseHandle(h);
}
static int kept(void)
{
  char c = '0';
  DWORD n = 0;
  HANDLE h = open_file(L"map-on", GENERIC_READ, OPEN_EXISTING);
  if (h == INVALID_HANDLE_VALUE) return -1;
  ReadFile(h, &c, 1, &n, 0);
  CloseHandle(h);
  return c >= '0' && c <= '9' ? c - '0' : 9;
}
static u32 get(u32 at) { u32 v = 0; return dipo_peek(at, &v, 4) ? v : 0; }

/* The words that lead into the library itself differ with where it is: they are counted from its start. Another library is kept in the file, to be read at home.
 * shortcut: at one place in twenty where it could be loaded an instruction looks like such a word, and it is refused. Not at 46FF0000, where it was in the
 * car; a list of the 2784 real ones would be needed for more. */
static int known(void)
{
  static u32 part[1024];
  u32 sum = 0x811C9DC5u;
  for (int pass = 0; pass < 2; pass++) {
    HANDLE h = pass ? open_file(L"library.bin", GENERIC_WRITE, CREATE_ALWAYS) : INVALID_HANDLE_VALUE;
    for (u32 at = lib + TEXT; at < lib + TEXT + TEXT_BYTES; at += sizeof part) {
      u32 n = lib + TEXT + TEXT_BYTES - at < sizeof part ? lib + TEXT + TEXT_BYTES - at : sizeof part;
      DWORD put;
      if (!dipo_peek(at, part, n)) { LOGE("[map] the library cannot be read at %x, error %u", at, GetLastError()); if (pass) CloseHandle(h); return 0; }
      if (pass) WriteFile(h, part, n, &put, 0);
      else for (u32 i = 0; i < n / 4; i++) sum = (sum ^ (part[i] - lib < LIB_BYTES ? part[i] - lib : part[i])) * 0x01000193u;
    }
    if (pass) CloseHandle(h);
    else if (sum == TEXT_SUM) return 1;
    else LOGE("[map] this DipoClient.dll is another one: %x. Nothing is changed", sum);
  }
  return 0;
}

/* The unit ends its CarPlay library when the iPhone is unplugged and sets it up again for the next one, with a new server that has the library's own
 * pointer: it is changed again each time. 1: it leads to `to`; 0: there is no server now, or it is not ready; -1: another program has changed it */
static int attach(int in)
{
  u32 client = get(lib + CLIENT_AT), server = client ? get(client) : 0, now[3] = { 0 }, ours = AT(thunk[HOOK_SESSION]), its = lib + SESSION_AT, to = in ? ours : its;
  if (!server || !dipo_peek(server + SERVER_COPY, now, sizeof now) || !now[0] || !now[2]) return 0;
  if (now[2] == to) return 1;
  if (now[0] != lib + COPY_AT || (now[2] != its && now[2] != ours)) return -1;
  if (!dipo_poke(server + SERVER_SESSION, &to, 4)) return 0;
  LOG("[map] the server at %x now leads to %s", server, in ? "ours" : "the library again");
  return 1;
}

static int earlier(void)                               /* a start before this one has put it into this DiPO.exe */
{
  u32 at = 0, head[4] = { 0 };
  DWORD n = 0;
  HANDLE h = open_file(L"map-at", GENERIC_READ, OPEN_EXISTING);
  if (h == INVALID_HANDLE_VALUE) return 0;
  int ok = ReadFile(h, &at, 4, &n, 0) && n == 4 && at && dipo_peek(at, head, sizeof head) && head[0] == INSIDE_MAGIC && head[2] == at && head[3] == lib;
  CloseHandle(h);
  if (!ok) return 0;
  there = at;
  LOG("[map] it is in DiPO.exe already, at %x", at);
  return 1;
}

static int install(void)
{
  static const u16 DOES_AT[DOES] = { 0x9110, 0x90A0, 0x909C, 0x914C, 0x928C, 0x92C0, 0x92A0, 0x9274, 0x92B8 };      /* + 0x50000: where the library has them */
  void (*const HOOK[HOOKS])(void) = { inside_session, inside_info, inside_setup };
  HANDLE core = dll_load("coredll.dll");
  void *(*room)(HANDLE, void *, DWORD, DWORD, DWORD) = dll_function(core, "VirtualAllocEx");
  BOOL (*flush)(HANDLE, const void *, DWORD) = dll_function(core, "FlushInstructionCache");
  u32 from = (u32)inside_begin & ~1u;                  /* a function's address has the lowest bit set: Thumb */
  u32 code = ((u32)inside_end & ~1u) - from, data = (sizeof(inside) + 15) & ~15u, front = (data + code + 4095) & ~4095u, bytes = front + INSIDE_IN + INSIDE_RING;
  u8 *mine = ihu_alloc(front), *back = ihu_alloc(front);
  inside *p = (inside *)(void *)mine;
  int ok = 0;
  if (!room || !flush || !mine || !back) goto end;
  for (int i = 0; i < DOES; i++) if (!(p->does[i] = get(lib + 0x50000 + DOES_AT[i]))) { LOGE("[map] the library has no function %d", i); goto end; }
  u32 at = (u32)room(dipo_process(), 0, bytes, 0x3000, 0x40);      /* MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE */
  if (!at) { LOGE("[map] no memory in DiPO.exe, error %u", GetLastError()); goto end; }
  p->magic = INSIDE_MAGIC; p->bytes = bytes; p->self = at; p->lib = lib;
  p->in = (u8 *)(at + front); p->ring = p->in + INSIDE_IN;
  p->reader = at + data + ((u32)inside_reader - from);
  for (int i = 0; i < HOOKS; i++) {
    p->thunk[i][0] = 0xE59FC000; p->thunk[i][1] = 0xE59FF000; p->thunk[i][2] = at;
    p->thunk[i][3] = at + data + ((u32)HOOK[i] - from);
  }
  p->width = MAP_W; p->height = MAP_H; p->wide_mm = 115; p->high_mm = 69; p->fps = 30;
  p->safe[0] = SAFE_X; p->safe[1] = SAFE_Y; p->safe[2] = SAFE_W; p->safe[3] = SAFE_H;
  p->listener = p->conn = ~0u;
  fmt(p->key_url, sizeof p->key_url, "initialURL"); fmt(p->key_extended, sizeof p->key_extended, "extendedFeatures"); fmt(p->key_enabled, sizeof p->key_enabled, "enabledFeatures");
  fmt(p->alt, sizeof p->alt, "altScreen"); fmt(p->areas, sizeof p->areas, "viewAreas"); fmt(p->key_first, sizeof p->key_first, "initialViewArea"); fmt(p->key_safe, sizeof p->key_safe, "safeArea");
  fmt(p->key_x, sizeof p->key_x, "originXPixels"); fmt(p->key_y, sizeof p->key_y, "originYPixels");
  fmt(p->id, sizeof p->id, "b8000000-5056-4d41-8000-0000000000b8");
  fmt(p->url, sizeof p->url, "maps:/car/instrumentcluster?showETA=yes&maneuverLayout=topAligned");
  memcpy(mine + data, (const void *)from, code);
  LOG("[map] going into DiPO.exe: %u bytes of code, all of it %u KB at %x; the library at %x", code, bytes >> 10, at, lib);
  log_sync();
  if (!dipo_poke(at, mine, front) || !dipo_peek(at, back, front) || memcmp(mine, back, front)) { LOGE("[map] it did not arrive whole"); goto end; }
  flush(dipo_process(), (void *)at, front);
  there = at; ok = 1;
  DWORD n;
  HANDLE h = open_file(L"map-at", GENERIC_WRITE, CREATE_ALWAYS);
  if (h != INVALID_HANDLE_VALUE) { WriteFile(h, &at, 4, &n, 0); CloseHandle(h); }
end:
  if (mine) ihu_free(mine);
  if (back) ihu_free(back);
  return ok;
}

/* ---- from DiPO.exe's ring to ours. carplay.c's thread fills it, and the map's thread empties it; both rings have the same places ---- */
static u8 *ring;
static lock lk;
static HANDLE work, out_event;
static struct { u32 number, from, put; int live; } stream;      /* under lk. number: which one, 0: none; from: where it begins; put: how far it is here; live: 0: it is over, or it is not wanted */
static volatile u32 eaten;                             /* how far the map's thread is, in the stream `eating` */
static volatile u32 eating, lost;                      /* lost: the number of a stream of which something is missing */
static volatile int showing, no_screen, quit, held;    /* held: the display was in use when Lysview last ended, and that was not in order */

static void feed(u32 its_ring, u32 number, u32 start, u32 put, int live)
{
  if (number != stream.number && number) {
    if (!ring && !(ring = ihu_alloc(INSIDE_RING))) { LOGE("[map] no memory"); return; }
    LOG("[map] stream %u: %u kB of it are there already", number, (put - start) >> 10);
    lock_in(&lk); stream.number = number; stream.from = stream.put = start; stream.live = live; lock_out(&lk);
  }
  if (stream.live != live) { lock_in(&lk); stream.live = live; lock_out(&lk); SetEvent(work); }
  if (!live || !number || lost == number) return;
  u32 at = stream.put, done = eating == number ? eaten : stream.from, n = put - at, room = INSIDE_RING - (at - done), end = INSIDE_RING - (at & (INSIDE_RING - 1)), now = 0;
  if (n > 64u << 10) n = 64u << 10;                    /* a little with each turn: this thread also hands on CarPlay's pictures */
  if (n > room) n = room;
  if (n > end) n = end;
  if (!n) return;
  int ok = dipo_peek(its_ring + (at & (INSIDE_RING - 1)), ring + (at & (INSIDE_RING - 1)), n) && dipo_peek(AT(put), &now, 4);
  if (!ok) return;
  if (now - at > INSIDE_RING - INSIDE_IN - 8) { LOGE("[map] stream %u: its start is gone, %u kB have come", number, (now - start) >> 10); lost = number; SetEvent(work); return; }      /* or it was being written over while it was read */
  lock_in(&lk); stream.put = at + n; lock_out(&lk);
  SetEvent(work);
}

/* ---- the map's thread ---- */
void row_colours(u32 *to, const u8 *y, const u8 *u, const u8 *v, int n);
static h264_picture got;
static volatile int whole;
static int decoding, tries_file;
static u32 opened_at, shown_at, pictures, drawn, drawn_was, no_time, fresh, took[3], most[3];      /* fresh: pieces written; took: decoding, colours, the display */

int map_got(const h264_picture *p)                     /* these two on the decoder's thread */
{
  if (p->w != MAP_W || p->h != MAP_H) { LOGE("[map] a picture of %dx%d", p->w, p->h); return -1; }
  h264_hold(p); got = *p;
  return 0;
}
void map_out(int is_whole) { whole = is_whole; SetEvent(out_event); }

static int one(const u8 *p, u32 n, int picture)        /* 1: decoded, and `got` is it; -2: the decoder is still at it, and must not be given more */
{
  whole = -1; got.of = 0;
  ResetEvent(out_event);
  if (!h264_give(p, (int)n, picture ? 2 : 0)) return -1;
  for (u32 t = GetTickCount(); WaitForSingleObject(out_event, 50); ) {      /* the display goes back before the decoder is closed, also if that hangs */
    u32 since = GetTickCount() - t;
    if (quit || since > (map_yields ? 1000u : 5000u)) return -2;
  }
  if (whole > 0 || !got.of) return whole;
  h264_release(&got);
  return -1;
}

static void trying(int on)                             /* a file that is there while the display is new to us: if Lysview ends in between, it is left alone next time */
{
  if (tries_file == on) return;
  tries_file = on;
  mark(L"map-try", on);
  if (on) log_sync();
}

static h264_picture in[2];                             /* what is in each of the display's two pictures: the decoder leaves it as it is for us */
static void off_display(void) { dim_close(); showing = 0; h264_release(&in[0]); h264_release(&in[1]); }

static void put_away(void)                             /* the car's own picture is back, and the decoder is free */
{
  if (showing) { off_display(); LOG("[map] the driver display is the car's again: %u of %u pictures were drawn", drawn, pictures); }
  trying(0);
  if (decoding) { map_decoder(0); decoding = 0; h264_release(&got); }      /* one that came after one() had given up */
}

static int same(const u8 *a, const u8 *b, int n) { for (; n; n -= 4, a += 4, b += 4) if (*(const u32 *)(const void *)a != *(const u32 *)(const void *)b) return 0; return 1; }

/* The display's memory has no cache and takes a write at a time: a whole picture took 25 ms in the car. From one picture to the next three quarters of the
 * map stay as they are, so only what differs from the picture that is there already is written, in pieces of 16 dots. */
static void draw(u32 now)
{
  static u32 line[MAP_W] __attribute__((aligned(64)));
  int row, k;
  u32 *to;
  if (!showing) {
    trying(1);
    if (!dim_open()) { no_screen = 1; trying(0); return; }
    showing = 1; opened_at = now;
    LOG("[map] the map is on the driver display");
  } else if (now - opened_at > WELL_MS) { trying(0); stayed = 1; }
  to = dim_begin(&row, &k) + MAP_TOP * row;
  const h264_picture *was = &in[k];
  for (int y = 0; y < MAP_H; y++, to += row) {
    const u8 *l = got.y + y * got.y_row, *u = got.u + y / 2 * got.uv_row, *v = got.v + y / 2 * got.uv_row;
    const u8 *wl = was->y + y * was->y_row, *wu = was->u + y / 2 * was->uv_row, *wv = was->v + y / 2 * was->uv_row;
    for (int x = 0, n; x < MAP_W; x += n) {
      for (n = 0; x + n < MAP_W; n += 16) {
        int at = x + n, c = at / 2;
        if (was->of && same(l + at, wl + at, 16) && same(u + c, wu + c, 8) && same(v + c, wv + c, 8)) break;
      }
      if (!n) { n = 16; continue; }
      row_colours(line, l + x, u + x / 2, v + x / 2, n);
      copy_fast(to + x, line, (u32)n * 4);
      fresh += (u32)n / 16;
    }
  }
  h264_release(&in[k]); h264_hold(&got); in[k] = got;
  u32 t = GetTickCount();
  took[1] += t - now; if (t - now > most[1]) most[1] = t - now;
  if (!dim_end()) { off_display(); no_screen = 1; trying(0); return; }
  now = GetTickCount();
  took[2] += now - t; if (now - t > most[2]) most[2] = now - t;
  shown_at = now; drawn++;
}

static int settings(const u8 *a, u32 n, u8 *to, u32 room)      /* an "avcC" record: each with its length in two bytes, after how many there are. Gives the bytes, 0: not to be read */
{
  static const u8 code[4] = { 0, 0, 0, 1 };
  u32 k = 5, o = 0;
  if (n < 7 || a[0] != 1 || (a[4] & 3) != 3) return 0;
  for (int kind = 0; kind < 2; kind++) {
    if (k >= n) return 0;
    for (int count = kind ? a[k++] : a[k++] & 31; count; count--) {
      u32 l = n - k >= 2 ? (u32)a[k] << 8 | a[k + 1] : 0;
      if (!l || l > n - k - 2 || o + 4 + l > room) return 0;
      memcpy(to + o, code, 4); memcpy(to + o + 4, a + k + 2, l);
      o += 4 + l; k += 2 + l;
    }
  }
  return (int)o;
}

static int two_wait(u32 at, u32 put)                   /* the iPhone often sends two close together: the first of them is still drawn, or the map would jerk */
{
  if (put - at < 8) return 0;
  u32 all = 8 + ((*(u32 *)(void *)(ring + (at & (INSIDE_RING - 1))) + 3) & ~3u);
  return put - at >= all && put - at - all >= 8;
}

static int step(u32 number, u32 *at, u32 put)          /* one piece. 0: there is none that is whole; -1: the stream cannot be gone on with */
{
  static u8 *piece;
  static u8 set[1024];
  static int set_n;
  u32 head[2], mask = INSIDE_RING - 1;
  if (put - *at < 8) return 0;
  head[0] = *(u32 *)(void *)(ring + (*at & mask)); head[1] = *(u32 *)(void *)(ring + ((*at + 4) & mask));
  u32 n = head[0], all = (n + 3) & ~3u, from = (*at + 8) & mask, first = INSIDE_RING - from < n ? INSIDE_RING - from : n;
  if (n > INSIDE_IN || head[1] > 1) { LOGE("[map] a piece of %u bytes, kind %x", n, head[1]); return -1; }
  if (put - *at < 8 + all) return 0;
  if (!piece && !(piece = ihu_alloc(INSIDE_IN + H264_PADDING))) return -1;
  copy_fast(piece, ring + from, first); copy_fast(piece + first, ring, n - first);
  *at += 8 + all;
  lock_in(&lk); if (stream.number == number) eaten = *at; lock_out(&lk);
  if (head[1]) { set_n = settings(piece, n, set, sizeof set); LOG("[map] the stream's settings, %u bytes: %d", n, set_n); return set_n ? 1 : -1; }
  h264_info i;
  for (u32 k = 0; k < n; ) {                           /* the lengths of its units come out at its end, or it was not read with the right key */
    u32 l = n - k > 4 ? (u32)piece[k] << 24 | (u32)piece[k + 1] << 16 | (u32)piece[k + 2] << 8 | piece[k + 3] : 0;
    if (!l || l > n - k - 4) { LOGE("[map] a picture of %u bytes cannot be read", n); return -1; }
    k += 4 + l;
  }
  set_start_codes(piece, n);
  h264_look(&i, piece, n);
  if (!(i.types & (1 << 5 | 1 << 1))) return 1;        /* no picture in it */
  if (!decoding) {
    if (!map_decoder(1)) { LOGE("[map] the decoder is not to be had"); return -1; }
    decoding = 1; pictures = drawn = drawn_was = no_time = fresh = 0;
  }
  if (set_n && one(set, (u32)set_n, 0) == -2) return -1;                  /* there is no picture in them, and it says so */
  set_n = 0;
  u32 t = GetTickCount();
  if (one(piece, n, 1) <= 0) { LOGE("[map] picture %u is not whole, %u bytes", pictures, n); return -1; }
  u32 now = GetTickCount();
  pictures++; took[0] += now - t; if (now - t > most[0]) most[0] = now - t;
  if (two_wait(*at, stream.put) && now - shown_at < 500) no_time++; else if (!no_screen) draw(now);
  h264_release(&got);
  if (pictures % 500 == 0) {
    LOG("[map] %u pictures, %u drawn, %u had no time; ms on average and at most: decoding %u, %u; colours %u, %u; the display %u, %u; %u of 100 dots were new", pictures, drawn, no_time, took[0] / 500, most[0], took[1] / 500, most[1], took[2] / 500, most[2],
      drawn == drawn_was ? 0 : fresh / (drawn - drawn_was) * 100 / (MAP_W / 16 * MAP_H));
    drawn_was = drawn; fresh = 0;
    memset(took, 0, sizeof took); memset(most, 0, sizeof most);
  }
  return 1;
}

static DWORD map_thread(void *unused)
{
  u32 at = 0, mine = 0;
  (void)unused;
  touch_stack(8);
  dim_repair();
  for (;;) {
    WaitForSingleObject(work, 250);
    for (;;) {
      lock_in(&lk);
      u32 number = stream.number, from = stream.from, put = stream.put;
      int live = stream.live && !quit;
      if (number != eating) { eaten = from; eating = number; }
      lock_out(&lk);
      if (number != mine) { put_away(); mine = number; at = from; no_screen = 0; }
      if (map_yields && decoding) { LOG("[map] the decoder is needed for CarPlay itself"); lost = mine; }
      if (!live || lost == mine) { if (decoding) lost = mine; put_away(); break; }      /* without the pictures between, it cannot be gone on with */
      int r = step(mine, &at, put);
      if (r < 0) lost = mine;
      if (!r) break;
    }
    int ends = quit;                                   /* it may have come since the stream was looked at, with our picture still there */
    if (ends) put_away();
    if (!showing) dim_close();                         /* nothing to do as a rule: if the car's own picture could not be put back, it is tried again */
    if (ends) { quit = 2; return 0; }
  }
}

/* ---- on carplay.c's thread ---- */
void map_gone(void)                                    /* DiPO.exe has ended, and with it all that was in it */
{
  if (on && bad >= 0) keep(bad + HURT);                /* it may have been ours that ended it */
  new_at = 0;
  if (work) { lock_in(&lk); stream.live = 0; stream.number = 0; lock_out(&lk); lost = 0; SetEvent(work); }
  there = lib = its_ring = 0; on = 0; map_state = MAP_OFF;
}

static void ready(void)
{
  if (work) return;
  lock_init(&lk);
  out_event = CreateEventW(0, 0, 0, 0); work = CreateEventW(0, 0, 0, 0);
  held = marked(L"map-try"); bad = kept(); again = bad >= 0;
  if (held) LOGE("[map] Lysview was ended while the driver display was new to it: it is left alone until the map is turned on again");
  if (!thread_start("the map", map_thread, 0, 128 * 1024, 252)) quit = 2;      /* below all others here */
}

void map_beat(u32 now, u32 slot, u32 session)          /* slot: where DiPO.exe has the address of dipo_command_request_ui; session: 1: no iPhone, 3, 4: with CarPlay */
{
  ready();
  static u32 looked, tried, fed;
  static struct { u32 infos, sessions, untold, setups, asked, came, ended, pictures, good, port, error, start, put, thread, listener, conn; } is, was;
  typedef char counters_check[__builtin_offsetof(inside, conn) - __builtin_offsetof(inside, infos) + 4 == sizeof is ? 1 : -1];
  (void)sizeof(counters_check);
  if (lib <= 1) {                                      /* once for each DiPO.exe; again if that had only just started */
    u32 at = get(slot);
    lib = at - UI_AT;
    if (!lib || lib & 0xFFF) {
      lib = 1;
      if (!changed) return;
      if (on) LOGE("[map] the library is not where it should be: %x", at);
    } else if (earlier() && get(AT(on)) && !changed) { on = 1; map_state = MAP_WAITS; if (!again) { keep(HURT); new_at = now | 1; } }
  }
  int by_itself = 0;
  if (again && !changed && !on) {                      /* the library is there now */
    LOG("[map] it was on when the unit was last on; what went badly since: %d", bad);
    if (held || bad >= GIVE_UP) map_state = MAP_HELD; else on = changed = by_itself = 1;
  }
  again = 0;
  if (changed) {
    changed = stayed = 0; new_at = 0;
    if (!by_itself) keep(-1);
    if (on && !there) {
      if (lib == 1 || !known()) map_state = MAP_OTHER;
      else { keep((by_itself ? bad : 0) + HURT); if (!install()) map_state = MAP_FAILED; }
      if (!there) { on = 0; return; }
    }
    if (there) {
      if (on) { held = 0; tries_file = 1; trying(0); }      /* also of a run before this one */
      u32 v = (u32)on, left = SESSIONS, none = 0;
      if (!dipo_poke(AT(untold), &none, 4) || !dipo_poke(AT(left), &left, 4) || !dipo_poke(AT(on), &v, 4)) { on = 0; map_state = MAP_FAILED; return; }
      if (!on) attach(0); else { if (bad < 0) keep(HURT); new_at = now | 1; }
      LOG("[map] turned %s", on ? "on" : "off");
    }
    map_state = on ? MAP_WAITS : MAP_OFF;
  }
  if (new_at && (int)(now - new_at) > WELL_MS) { new_at = 0; keep(bad - HURT + 1); }
  if (stayed) { stayed = 0; if (on && !new_at && bad > 0) keep(0); }
  if (!there || (!its_ring && !(its_ring = get(AT(ring))))) return;
  if (on && now - tried >= 8) {                        /* the iPhone connects a second and a half after there is a new server */
    tried = now;
    if (attach(1) < 0) { u32 none = 0; LOGE("[map] another program is there already"); on = 0; new_at = 0; dipo_poke(AT(on), &none, 4); map_state = MAP_FAILED; }
  }
  if (now - fed < 8 || !dipo_peek(AT(infos), &is, sizeof is)) return;
  fed = now;
  if (on && is.untold && bad >= 0 && bad < GIVE_UP) keep(GIVE_UP);      /* three iPhones were told in vain: not three more after each start */
  feed(its_ring, is.came, is.start, is.put, on && !held && session != 1 && is.conn != ~0u);
  if (now - looked < 200) return;
  looked = now;
  u32 client = get(lib + CLIENT_AT), x = client && session != 1 ? get(client + 4) : 0;
  int hears = x && get(x + SESSION_COPY) == AT(thunk[HOOK_INFO]);      /* the iPhone that is there now; the counters also know those before it */
  if (memcmp(&is, &was, __builtin_offsetof(inside, pictures) - __builtin_offsetof(inside, infos)) || is.error != was.error || is.pictures / 1000 != was.pictures / 1000 || (is.good && !was.good)) {
    LOG("[map] connected %u and %u untold, told %u times, SETUPs %u, asked for the map %u; the stream has come %u, ended %u; pictures %u, readable %u; port %u, error %u, %u kB",
      is.sessions, is.untold, is.infos, is.setups, is.asked, is.came, is.ended, is.pictures, is.good, is.port, is.error, is.put >> 10);
    was = is;
  }
  int comes = is.came && is.conn != ~0u && session != 1;
  if (on) map_state = held ? MAP_HELD : comes && lost == is.came ? MAP_LOST : comes && no_screen ? MAP_NO_SCREEN : comes ? showing ? MAP_SHOWS : MAP_ASKED : is.untold ? MAP_USED_UP : is.infos && hears ? MAP_TOLD : MAP_WAITS;
}

void map_set(int want) { on = want != 0; changed = 1; }
/* The unit often ends Lysview when an iPhone is plugged in, up to three seconds before the library has the server for it (runs 17 to 35 in the car): so it
 * is still waited for here, or that iPhone would hear nothing */
void map_end(void)
{
  if (changed && !on) {                                /* turned off a moment ago */
    u32 none = 0;
    new_at = 0; keep(-1);
    if (there) { dipo_poke(AT(on), &none, 4); attach(0); }
  }
  if (new_at) { new_at = 0; keep(bad - HURT + 1); }    /* the unit starts Lysview when it starts, and often ends it after 17 seconds: that is in order */
  if (work && quit != 2) { quit = 1; SetEvent(work); }              /* the car's own picture first, also when DiPO.exe has ended */
  for (u32 since = GetTickCount(); GetTickCount() - since < 5000 && ((there && on && !attach(1)) || quit == 1); ) Sleep(4);
  if (quit == 1) LOGE("[map] its thread does not end");
}
