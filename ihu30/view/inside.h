/* inside.h - what inside.c, which runs in the unit's DiPO.exe, and map.c, which runs in Lysview, have in common */
#pragma once
#include "util.h"

enum { INSIDE_MAGIC = 0x33544D03, INSIDE_IN = 512 << 10, INSIDE_RING = 4 << 20, SESSIONS = 3, LASTS = 100 };
/* the magic is raised with every change of this file or of inside.c. IN: the largest piece of a stream; RING: a power of two, about 50 seconds of the map,
 * as the unit may end Lysview when the iPhone connects, and the iPhone sends one key picture only, at the start */
enum { HOOK_SESSION, HOOK_INFO, HOOK_SETUP, HOOKS };
enum { DO_THREAD, DO_WAIT, DO_CLOSE, DO_TICKS, DO_ACCEPT, DO_RECV, DO_CLOSESOCKET, DO_IOCTL, DO_SELECT, DOES };

typedef struct {
  /* written by Lysview before anything runs */
  u32 magic, bytes;                                    /* bytes: of all, the buffers too */
  u32 self, lib;                                       /* where this is, and where DipoClient.dll is */
  u32 thunk[HOOKS][4];                                 /* ARM: ldr ip, [pc]; ldr pc, [pc]; this structure; the function */
  u32 does[DOES];                                      /* the system's functions, as the library has them */
  u32 reader;                                          /* where inside_reader is there: a function's address in the code itself would be Lysview's */
  u32 width, height, wide_mm, high_mm, fps;
  u32 safe[4];                                         /* x, y, width, height of what can be seen between the gauges */
  u8 *in, *ring;                                       /* in the ring, for each piece: its bytes, its kind (0: a picture, 1: the stream's settings), then the data, filled up to 4 */
  char key_url[12], key_extended[20], key_enabled[20], alt[12], id[40], url[96];
  char areas[12], key_first[16], key_x[16], key_y[16], key_safe[12];
  /* written by Lysview at any time */
  volatile u32 on, left;                               /* left: how many more iPhones get to hear of the second screen before one sends its map, which begins it anew. At 0 everything is as the unit has it, so one that does not stay with it comes back by itself */
  /* written inside */
  volatile u32 armed;                                  /* the session that hears of it */
  volatile u32 infos, sessions, untold, setups, asked, came, ended, pictures, good;      /* untold: iPhones that came when `left` was 0 */
  volatile u32 port, error;
  volatile u32 start, put;                             /* where in the ring the stream that came last begins, and where the next piece goes. They only go up */
  u32 thread;
  volatile u32 listener, conn;
  u32 aes[16];                                         /* the library's: 0x30 bytes */
  u8 key[16], iv[16], head[128];
} inside;

#ifdef __cplusplus
extern "C" {
#endif
void inside_begin(void), inside_end(void);
void inside_info(void), inside_session(void), inside_setup(void);
u32 inside_reader(inside *p);
#ifdef __cplusplus
}
#endif
