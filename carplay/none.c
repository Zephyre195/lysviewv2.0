/* none.c - Lysview CarPlay is Lysview's window and its CarPlay, and nothing else. What the shared files of ../view call of the rest is
 * empty here: Android Auto, the browser, the dashboard's data. */
#include "unit.h"
#include "web.h"
#include "../auto/link.h"

volatile int android_state;
void android_set(int on) { (void)on; }
void android_beat(void) {}
void android_show(int on) { (void)on; }
void android_command(int what, int value) { (void)what; (void)value; }
unsigned android_pictures(void) { return 0; }
const u8 *android_take(const u8 **uv, int *w, int *h, int *fresh) { (void)uv; (void)w; (void)h; (void)fresh; return 0; }
void android_end(void) {}
void android_look(link_state *s) { (void)s; }

volatile int web_state;
void web_command_in(int what, int value) { (void)what; (void)value; }
void web_beat(void) {}
unsigned web_picture(void) { return 0; }
int web_progress(void) { return 0; }
int web_typing(void) { return 0; }
unsigned web_text(const u16 **url, const u16 **title) { (void)url; (void)title; return 0; }
const u32 *web_take(int *w, int *h, int *fresh) { (void)w; (void)h; (void)fresh; return 0; }
void web_taken(void) {}

char car_says[220];
void car_beat(void) {}
void car_normal(void) {}

int online_granted;
char online_at[32];
u16 online_kept[160], online_chosen[160];
void online_start(void) {}
void online_ask(int site) { (void)site; }
void online_beat(int free) { (void)free; }
void online_road(void *engine) { (void)engine; }
void online_keep(int which, int c) { (void)which; (void)c; }
void place_beat(void) {}
