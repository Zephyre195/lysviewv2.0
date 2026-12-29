/* GPL-2.0. Only the render thread consumes refresh requests.
 * A missing frame cannot consume the request. Never count an old image as new. */
#pragma once
static unsigned refresh_epoch;
static unsigned uploaded_epoch;
static void request_refresh(void)
{
  __atomic_add_fetch(&refresh_epoch, 1u, __ATOMIC_RELEASE);
}
static unsigned refresh_ticket(void)
{
  return __atomic_load_n(&refresh_epoch, __ATOMIC_ACQUIRE);
}
static int refresh_pending(unsigned ticket)
{
  return ticket != uploaded_epoch;
}
static void refresh_submitted(unsigned ticket)
{
  uploaded_epoch = ticket;
}
