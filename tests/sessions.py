"""Exercise two copies of the production frame pool with virtual time. No device I/O."""
from pathlib import Path
from tempfile import TemporaryDirectory
from subprocess import run
import os
src=Path('view/video.c').read_text()
pool=src[src.index('static int to_fill('):src.index('#ifdef SECOND',src.index('static int to_fill('))]
readers=src[src.index('const u8 *video_take('):src.index('static void threads(void)\n{')]
prefix=r"""
#include <cassert>
#include <cstdlib>
#include <cstdio>
#include <cstdint>
#include <mutex>
#include <thread>
#include <condition_variable>
using u32=uint32_t;
using u8=unsigned char;
#define READ_SHARED(v) __atomic_load_n(&(v),__ATOMIC_SEQ_CST)
struct Stream {
  std::mutex guard;
  int newest=-1, showing=-1, looking=-1, is_fresh=0, pic_w=0, pic_h=0, lk=0, work=1;
  unsigned asked=0,wanted=0,writing=0,video_pictures=0,allocations=0,live=0;
  u8 *picture[4]={};
  u32 picture_room[4]={},pic_came[4]={};
  void lock_in(int *p){guard.lock();assert(!*p); *p=1;}
  void lock_out(int *p){assert(*p); *p=0;guard.unlock();}
  void *ihu_alloc(unsigned n){++allocations;++live;assert(live<=5);return malloc(n);}
  void ihu_free(void *p){assert(live);--live;free(p);}
"""
suffix=r"""
  void change(int on){lock_in(&lk);change_session(on);lock_out(&lk);}
  void frame(int w,int h,unsigned time,bool map) {
    unsigned bytes=w*h*3/2;
    int id=to_fill(bytes,asked);
    assert(id>=0 && id!=looking && id!=showing && id!=newest);
    picture[id][0]=time&255;picture[id][bytes-1]=123;
    assert(publish_picture(id,asked,w,h,time));
    const u8 *uv=nullptr;
    int cw=0,ch=0,fresh=0;
    const u8 *y=map?video_look(&uv,&cw,&ch):video_take(&uv,&cw,&ch,&fresh);
    assert(y && (map||fresh) && cw==w && ch==h && uv==y+w*h && *y==(time&255) && y[bytes-1]==123);
    assert(!lk && live<=4);
  }
  void disconnect() {
    unsigned prior=asked, count=video_pictures;
    int id=to_fill(64,prior);assert(id>=0);
    change(0);
    assert(to_fill(64,prior)<0);
    change(1);
    assert(!publish_picture(id,prior,2,2,1));
    int w,h,f;const u8 *uv;
    assert(!video_take(&uv,&w,&h,&f)&&!video_look(&uv,&w,&h));
    assert(video_pictures==count && !writing);
  }
  ~Stream(){ for(auto p:picture) if(p)ihu_free(p); assert(!live); }
};
int main(){
  {
    Stream s;
    s.change(1);
    std::mutex gate;
    std::condition_variable cv;
    int phase=0;
    std::thread worker([&]{
      for(int i=0;i<1000;i++){
        std::unique_lock<std::mutex> g(gate);
        cv.wait(g,[&]{return phase==0;});
        unsigned old=s.asked;
        int id=s.to_fill(128,old);assert(id>=0);
        phase=1;cv.notify_one();
        cv.wait(g,[&]{return phase==2;});
        assert(!s.publish_picture(id,old,8,8,0));
        phase=0;cv.notify_one();
      }
    });
    for(int i=0;i<1000;i++){
      std::unique_lock<std::mutex> g(gate);
      cv.wait(g,[&]{return phase==1;});
      s.change(0);s.change(1);
      s.frame(8,8,i,false);
      phase=2;cv.notify_one();
    }
    worker.join();
    assert(!s.writing && s.video_pictures==1000);
    puts("PASS: 1000 ordered two-thread restarts with an old write pending");
  }
  Stream a,b;
  a.change(1);b.change(1);
  unsigned warm=0;
  for(unsigned i=0;i<72u*3600u*30u;i++){
    if(i%9720==0){int other=b.newest;a.disconnect();assert(b.newest==other);}
    if(i%9720==4860){int other=a.newest;b.disconnect();assert(a.newest==other);}
    a.frame(748,(i/30)%2?856:480,i,false);
    b.frame(640,(i/30)%2?384:440,i,true);
    if(i==120)warm=a.allocations+b.allocations;
    if(i>120)assert(a.allocations+b.allocations==warm);
  }
  printf("PASS: 72 virtual hours, %u synthetic frame events, 1600 independent reconnects, %u allocations total, none after warm-up\n",a.video_pictures+b.video_pictures,warm);
}
"""
with TemporaryDirectory() as d:
    path=Path(d)/'sessions.cpp'
    path.write_text(prefix+pool.replace('static ','').replace('= ihu_alloc','= (u8 *)ihu_alloc')+readers+suffix)
    sanitizer=os.environ.get('D04_SANITIZER','address,undefined')
    if sanitizer not in ('address,undefined','thread'):
        raise SystemExit('D04_SANITIZER must be address,undefined or thread')
    run(['clang++','-std=c++17','-O2','-fsanitize='+sanitizer,'-fno-sanitize-recover=all',str(path),'-o',d+'/test'],check=True)
    run([d+'/test'],check=True)
