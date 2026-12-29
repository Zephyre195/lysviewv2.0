#include "view/callback_gate.h"
#include <atomic>
#include <cassert>
#include <thread>

int main()
{
  callback_gate gate = {};
  std::atomic<bool> held{false}, release{false};
  callback_gate_open(&gate, 1);
  std::thread callback([&] {
    assert(callback_gate_enter(&gate, 1));
    held.store(true, std::memory_order_release);
    while (!release.load(std::memory_order_acquire)) std::this_thread::yield();
    callback_gate_leave(&gate);
  });
  while (!held.load(std::memory_order_acquire)) std::this_thread::yield();
  callback_gate_close(&gate);
  assert(!callback_gate_enter(&gate, 1));
  assert(!callback_gate_quiescent(&gate));
  release.store(true, std::memory_order_release);
  callback.join();
  assert(callback_gate_quiescent(&gate));

  callback_gate_open(&gate, 2);
  assert(!callback_gate_enter(&gate, 1));
  assert(callback_gate_enter(&gate, 2));
  callback_gate_leave(&gate);
  callback_gate_close(&gate);
  assert(callback_gate_quiescent(&gate));

  for (unsigned generation = 3; generation < 100003; ++generation) {
    callback_gate_open(&gate, generation);
    assert(!callback_gate_enter(&gate, generation - 1));
    assert(callback_gate_enter(&gate, generation));
    callback_gate_leave(&gate);
    callback_gate_close(&gate);
    assert(callback_gate_quiescent(&gate));
  }
}
