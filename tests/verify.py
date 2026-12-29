"""D03-derived host tests for D04, using synthetic buffers only."""
from pathlib import Path
import subprocess as sp, tempfile, re
v=Path('view/video.c').read_text()
s=Path('view/shell.cpp').read_text()
q=Path('qml/main.qml').read_text()
for word in ['Weather {','Fuel {','Browser {','Online {','Lights {','Town {','Android {','browser.','game.','https://']:
    assert word not in q, word
for word in ['web_beat(', 'online_beat(', 'place_beat(', 'android_beat(', 'online_ask(']:
    assert word not in s,word
for word in ['plane.command(7,','plane.command(1,','plane.command(2,','plane.command(44,','plane.mapQuiet']:
    assert word in q, word
stack=[]
for c in re.sub(r'"(?:[^"\\]|\\.)*"|//[^\n]*','',q):
    if c in '({[': stack.append(c)
    if c in ')}]': assert stack.pop()=='({['[')}]'.index(c)]
assert not stack
print('Dashboard static checks passed (no QML runtime)')
pool=v[v.index('static int to_fill('):v.index('#ifdef SECOND',v.index('static int to_fill('))]
watch=s[s.index('    unsigned now = GetTickCount(), count = __atomic_load_n(&map_pictures, __ATOMIC_SEQ_CST);'):s.index('    bool visible = allowed')]
test=r'''
#include <assert.h>
#include <stdbool.h>
#include <stdlib.h>
#include <limits.h>
#include "view/frame_bounds.h"
typedef unsigned u32;
typedef unsigned char u8;
#define READ_SHARED(v) __atomic_load_n(&(v),__ATOMIC_SEQ_CST)
static int newest=-1, showing=-1, looking=-1, lk, fail=-1, calls, allocated;
static u8 *picture[4];
static unsigned picture_room[4], writing, asked, wanted, pic_came[4], video_pictures;
static int is_fresh, pic_w, pic_h;
void lock_in(int *p){assert(!*p); *p=1;}
void lock_out(int *p){assert(*p); *p=0;}
void *ihu_alloc(unsigned n){assert(!lk);if(calls++==fail)return NULL; allocated++;return malloc(n);}
void ihu_free(void *p){assert(!lk);allocated--;free(p);}
''' +pool+ r'''
static unsigned tick,map_pictures,lastMapCount,lastMapChange;
static int watchingMap,quiet,carplay_busy,map_state=5,display_state=2;
enum { MAP_LIVE=5,DISPLAY_MAP=2 };
unsigned GetTickCount(void){return tick;}
void set(const char *key,int value){quiet=value;}
void update(unsigned t){tick=t;
''' +watch+ r'''
}
int main(void){
 change_session(1);
 for(int i=0;i<4;i++) {
   fail=calls;
   assert(to_fill(64,asked)==-1 && allocated==i && !lk && writing==((1u<<i)-1));
   int slot=to_fill(64,asked); assert(slot==i);
   picture[i][0]=42;
 }
 assert(to_fill(64,asked)==-1);
 for(int i=0;i<4;i++)assert(publish_picture(i,asked,8,4,0));
 showing=1;looking=2;
 fail=calls;assert(to_fill(128,asked)==-1 && !writing && picture[0][0]==42);
 assert(to_fill(128,asked)==0 && allocated==4 && picture[1][0]==42 && picture[2][0]==42);
 unsigned prior=asked;
 change_session(0);change_session(1);
 assert(!publish_picture(0,prior,8,4,0)&&newest==-1&&!writing);
 assert(to_fill(64,prior)==-1);
 asked=UINT_MAX;change_session(1);assert(!asked);
 for(int i=0;i<4;i++)ihu_free(picture[i]);
 assert(!allocated);
 for(unsigned i=0;i<2;i++){
   unsigned w=i?748:640,h=i?856:384,row=i?768:640,rows=i?864:384;
   unsigned n=row*(rows+h/2-1)+w;
   assert(frame_bounds(row,rows,0,0,w,h,8,n,n+8));
   for(unsigned j=0;j<n;j++) assert(!frame_bounds(row,rows,0,0,w,h,8,j,n+8));
   assert(!frame_bounds(row,rows,0,0,w,h,9,n,n+8));
   assert(!frame_bounds(row,rows,0,0,w+1,h,0,n,n));
   assert(!frame_bounds(row,rows,0,0,w,h,UINT_MAX,n,n));
 }
 assert(frame_bounds(640,480,0,0,640,480,0,460800,460800));
 assert(frame_bounds(768,512,0,8,640,464,16,589824,589840));
 assert(!frame_bounds(640,480,0,0,640,480,16,460799,460814));
 assert(!frame_bounds(640,480,0,0,640,480,16,460800,460815));
 assert(!frame_bounds(UINT_MAX,2,0,0,16,2,0,UINT_MAX,UINT_MAX));
 assert(!frame_bounds(16,12,0,0,16,8,0,255,255));
 assert(frame_bounds(16,12,2,4,12,8,0,288,288));
 assert(!frame_bounds(UINT_MAX,UINT_MAX,0,0,16,16,0,UINT_MAX,UINT_MAX));
 update(0);update(2999);assert(!quiet);update(3000);assert(quiet);
 map_pictures++;update(3001);assert(!quiet);
 carplay_busy=1;update(9000);assert(!quiet);
 carplay_busy=0;update(10000);assert(!quiet);
 display_state=0;update(16000);assert(!quiet);
 display_state=2;update(UINT_MAX-1000);update(1998);assert(!quiet);update(1999);assert(quiet);
}
'''
with tempfile.TemporaryDirectory() as folder:
    path=Path(folder)/'test.c';path.write_text(test)
    exe=path.with_suffix('')
    sp.run(['clang','-I.','-O1','-fsanitize=address,undefined','-fno-sanitize-recover=all',str(path),'-o',str(exe)],check=True)
    sp.run([str(exe)],check=True)
print('PASS: NV12 bounds, allocation failures, activity monitor, pause/resume and timer wrap')
