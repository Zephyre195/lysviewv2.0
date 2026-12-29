"""Exercise the actual draw routine with synthetic frames and recorded GL calls."""
from pathlib import Path
import subprocess as sp, tempfile
import re
s=Path('view/screen.c').read_text()
v=Path('view/video.c').read_text()
shell=Path('view/shell.cpp').read_text()
def between(text,a,b): return text[text.index(a):text.index(b,text.index(a))]
meta=between(shell,'static const unsigned shell_data[] = {','\n};')
meta_values=[int(n,0) for n in re.findall(r'0x[0-9a-fA-F]+|(?<![A-Za-z_])\d+',re.sub(r'/\*.*?\*/','',meta,flags=re.S))]
assert meta_values[4:6]==[9,14]
method_start=meta_values[5]
methods=[meta_values[method_start+i*5:method_start+(i+1)*5] for i in range(meta_values[4])]
assert [m[0] for m in methods]==[8,1,3,4,5,6,7,9,10]
assert [m[2] for m in methods]==list(range(59,68))
assert meta_values[method_start+meta_values[4]*5:method_start+meta_values[4]*5+10]==[43]*9+[0]
assert '"2sceneGraphInvalidated()"' in shell and '"1onContextLost()"' in shell
assert 'else if (id == 8) s->onContextLost();' in shell
pre=r'''
#include <assert.h>
#include <stdint.h>
#include <stddef.h>
#include "frame_bounds.h"
typedef unsigned char u8;
typedef unsigned u32;
enum { SCREEN_PHONE, SCREEN_WEB, SCREEN_ANDROID };
static struct { int w, x, y, cw, ch; } now={752,0,0,748,856};
typedef struct { u8 *data; unsigned offset,filled,room; } omx_buffer;
static unsigned port[2][16];
'''
pre+=between(v,'static int valid_output','static void keep(')
pre+=between(s,'enum {','};')+'};\n'
pre+=between(s,'static volatile int px','int screen_start')
pre+=between(s,'#include "refresh.h"','static const char vertex_text')
pre+=r'''
static int alignment=8, uploads, updates, drawn, setups, available=1, changed=1, interrupt;
static u8 pixels[750*856*3/2];
static const u8 *video_take(const u8 **uv,int *w,int *h,int *fresh){
 if(!available) return NULL;
 *uv=pixels+750*856;*w=750;*h=856;*fresh=changed;changed=0;return pixels;
}
static void upload(int w,int h,const u8 *data,int *counter){
 assert(alignment==1);
 if(*counter%2==0) {assert(w==375 && h==428 && data==pixels+750*856);}
 else {assert(w==750 && h==856 && data==pixels);}
 ++*counter;
 if(interrupt){interrupt=0;screen_refresh();}
}
#define glTexImage2D(a,b,c,w,h,e,f,g,data) upload(w,h,data,&uploads)
#define glTexSubImage2D(a,b,c,d,w,h,f,g,data) upload(w,h,data,&updates)
#define glGetIntegerv(k,p) do{*(p)=(k)==ALIGNMENT?alignment:0;if((k)==VIEWPORT){(p)[1]=0;(p)[2]=768;(p)[3]=1024;}}while(0)
#define glGetVertexAttribiv(a,b,p) (*(p)=0)
#define glPixelStorei(a,b) (alignment=(b))
#define glIsEnabled(a) 0
#define glDrawArrays(...) (++drawn)
#define set_up() (++setups,1)
#define web_take(...) NULL
#define android_take(...) NULL
#define GetTickCount() 0u
'''
for name in 'glActiveTexture glDisable glUseProgram glBindTexture web_taken glViewport glBindBuffer glEnableVertexAttribArray glVertexAttribPointer video_drawn glDisableVertexAttribArray glEnable LOG LOGD'.split():
 pre+='#define '+name+'(...) ((void)0)\n'
pre+=s[s.index('void screen_draw(void)'):]
pre+=r'''
int main(void) {
 unsigned stride, rows;
 port[1][13]=864;
 omx_buffer b={pixels,0,768*864*3/2,768*864*3/2};
 assert(valid_output(&b,&stride,&rows)&&stride==768&&rows==864);
 b.filled=748*856*3/2;assert(!valid_output(&b,&stride,&rows));
 b.data=NULL;assert(!valid_output(&b,&stride,&rows));
 screen_place(0,0,750,856,SCREEN_PHONE);screen_draw();
 assert(uploads==2&&screen_drawn==1&&alignment==8);
 changed=1;screen_draw();assert(updates==2&&screen_drawn==2);
 for(int i=0;i<1000;i++){
   int count=drawn,old=uploads;
   screen_place(0,0,0,0,0);screen_draw();
   screen_place(0,0,750,856,SCREEN_PHONE);
   available=0;screen_draw();assert(count==drawn&&uploads==old);
   available=1;screen_draw();screen_draw();
   assert(uploads==old+2&&alignment==8&&drawn==count+2&&screen_drawn==2);
 }
 interrupt=1;screen_refresh();screen_draw();assert(refresh_pending(refresh_ticket()));
 screen_draw();assert(!refresh_pending(refresh_ticket()));
 int old_setup=setups,old_uploads=uploads;
 program=19;web_program=23;texture[0]=29;texture[1]=31;texture[2]=37;tex_w=750;tex_h=856;web_w=32;web_h=32;
 screen_context_lost();
 assert(state==0&&program==0&&web_program==0&&!texture[0]&&!texture[1]&&!texture[2]&&!tex_w&&!tex_h&&!web_w&&!web_h);
 screen_draw();
 assert(setups==old_setup+1&&uploads==old_uploads+2&&screen_drawn==2);
 for(int i=0;i<1000;i++){
   old_setup=setups;old_uploads=uploads;
   screen_context_lost();screen_draw();
   assert(setups==old_setup+1&&uploads==old_uploads+2);
 }
}
'''
with tempfile.TemporaryDirectory() as d:
 p=Path(d)/'resume.c';p.write_text(pre)
 sp.run(['clang','-Iview','-O1','-fsanitize=address,undefined','-fno-sanitize-recover=all',str(p),'-o',str(p.with_suffix(''))],check=True)
 sp.run([str(p.with_suffix(''))],check=True)
print('PASS: 1000 hide/show cycles, missing frames, two-plane upload, GL alignment restore, overlapping refresh, 1001 context-loss resets, stride fallback')
