/* Keep decoder callbacks from touching per-handle state after shutdown or across a reopen. */
#pragma once

typedef struct {
  volatile unsigned generation;
  volatile unsigned enabled;
  volatile unsigned in_flight;
} callback_gate;

static void callback_gate_open(callback_gate *gate, unsigned generation)
{
  __atomic_store_n(&gate->generation, generation, __ATOMIC_SEQ_CST);
  __atomic_store_n(&gate->enabled, 1u, __ATOMIC_SEQ_CST);
}

static void callback_gate_close(callback_gate *gate)
{
  __atomic_store_n(&gate->enabled, 0u, __ATOMIC_SEQ_CST);
}

static int callback_gate_enter(callback_gate *gate, unsigned generation)
{
  __atomic_add_fetch(&gate->in_flight, 1u, __ATOMIC_SEQ_CST);
  if (__atomic_load_n(&gate->enabled, __ATOMIC_SEQ_CST) &&
      __atomic_load_n(&gate->generation, __ATOMIC_SEQ_CST) == generation)
    return 1;
  __atomic_sub_fetch(&gate->in_flight, 1u, __ATOMIC_SEQ_CST);
  return 0;
}

static void callback_gate_leave(callback_gate *gate)
{
  __atomic_sub_fetch(&gate->in_flight, 1u, __ATOMIC_SEQ_CST);
}

static int callback_gate_quiescent(const callback_gate *gate)
{
  return __atomic_load_n(&gate->in_flight, __ATOMIC_SEQ_CST) == 0;
}
