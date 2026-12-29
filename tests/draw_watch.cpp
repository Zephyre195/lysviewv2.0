#include "draw_watch.h"
#include <cassert>
#include <climits>
#include <cstdio>
int main() {
  DrawWatch w;
  unsigned t = UINT_MAX-900, d = UINT_MAX-4;
  assert(!w.sample(t,true,d,0));
  assert(!w.sample(t+200,true,++d,0));
  assert(!w.sample(t+1699,true,++d,0));
  assert(w.sample(t+1700,true,++d,0));
  for (unsigned i=0;i<10000;i++) assert(!w.sample(t+1800+i*200,true,++d,0));
  assert(w.retries==1);
  assert(!w.sample(3000000,true,++d,1));
  for (unsigned i=0;i<10000;i++) assert(!w.sample(3000200+i*200,true,d,1));
  for (unsigned j=0;j<1000;j++) {
    t=6000000+j*10000;
    assert(!w.sample(t,false,++d,1));
    assert(!w.sample(t+2000,false,++d,1));
    assert(!w.sample(t+3000,true,++d,1));
    assert(!w.sample(t+3200,true,++d,1));
    assert(w.sample(t+4800,true,++d,1));
    assert(!w.sample(t+6800,true,++d,1));
  }
  assert(w.retries==1001);
  puts("PASS: bounded redraw, static scene, 1000 suspension cycles, counter wrap");
}
