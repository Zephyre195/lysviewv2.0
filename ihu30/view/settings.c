/* settings.c - how the iPhone is to draw its picture, as chosen on the page: one digit in a file. The file "settings" of earlier versions is not read:
 * what was chosen there was for the processor, and must not switch on what the unit's own decoder has not shown yet. */
#include "unit.h"

volatile int picture_as;

static HANDLE file(DWORD how, DWORD make)
{
  static wchar_t path[300];
  wsprintfW(path, L"%schoice", g_data);
  return CreateFileW(path, how, 0, 0, make, FILE_ATTRIBUTE_NORMAL, 0);
}
static void tell(void) { LOG("[settings] the picture: %s", picture_as == AS_SMOOTH ? "60 a second" : picture_as == AS_FINE ? "finer" : "as usual"); }

void settings_load(void)
{
  char c = 0;
  DWORD n = 0;
  HANDLE h = file(GENERIC_READ, OPEN_EXISTING);
  if (h != INVALID_HANDLE_VALUE) {
    if (ReadFile(h, &c, 1, &n, 0) && n == 1 && c >= '0' && c <= '0' + AS_FINE) picture_as = c - '0';
    CloseHandle(h);
  }
  tell();
}

void settings_set(int as)
{
  DWORD n = 0;
  if (as < AS_USUAL || as > AS_FINE) return;
  picture_as = as;
  char c = (char)('0' + as);
  HANDLE h = file(GENERIC_WRITE, CREATE_ALWAYS);
  if (h == INVALID_HANDLE_VALUE || !WriteFile(h, &c, 1, &n, 0) || n != 1) LOGE("[settings] cannot be kept, error %u", GetLastError());
  if (h != INVALID_HANDLE_VALUE) CloseHandle(h);
  tell();
}
