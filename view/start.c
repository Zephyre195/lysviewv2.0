/* start.c - what every other file needs first: threads, the unit's libraries, the way out of a crash, and the owner's own picture of the car
 * from a USB stick with a folder named Lysview. From SensusMirror's log.c; Lysview itself keeps no log. */
#include "unit.h"

const wchar_t *g_data;
volatile int own_picture;

/* makes `to` the same as `from`: what is missing is added */
static int bring(const wchar_t *from, const wchar_t *to, const wchar_t *stick)
{
  static BYTE b[32768];
  DWORD n, put, at, size;
  u64 free = 0;
  int ok = 1;
  HANDLE a = CreateFileW(from, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, 0, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, 0);
  if (a == INVALID_HANDLE_VALUE) return 0;
  HANDLE c = CreateFileW(to, GENERIC_WRITE, 0, 0, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, 0);
  if (c == INVALID_HANDLE_VALUE) { CloseHandle(a); return 0; }
  at = GetFileSize(c, 0); size = GetFileSize(a, 0);
  if (at > size) { CloseHandle(c); c = CreateFileW(to, GENERIC_WRITE, 0, 0, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, 0); at = 0; }
  if (c == INVALID_HANDLE_VALUE) { CloseHandle(a); return 0; }
  if (at < size && GetDiskFreeSpaceExW(stick, &free, 0, 0) && free < size - at + 65536) ok = 0;      /* full: not tried, or it would be every five seconds */
  else if (at < size) {
    SetFilePointer(a, (LONG)at, 0, FILE_BEGIN);
    SetFilePointer(c, (LONG)at, 0, FILE_BEGIN);
    while (ok && ReadFile(a, b, sizeof b, &n, 0) && n) ok = WriteFile(c, b, n, &put, 0) && put == n;
    FlushFileBuffers(c);
  }
  CloseHandle(c);
  CloseHandle(a);
  return ok;
}

/* the owner's own picture of the car, Lysview\car.png and car-day.png on the stick, made by art/car.py: kept in data, where qml/main.qml looks for it.
 * shortcut: seen as new by its size only, and one that replaces another is shown from the next start on; more if somebody misses it */
static DWORD size_of(const wchar_t *name)
{
  HANDLE f = CreateFileW(name, GENERIC_READ, FILE_SHARE_READ, 0, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, 0);
  DWORD n = f == INVALID_HANDLE_VALUE ? 0 : GetFileSize(f, 0);
  if (f != INVALID_HANDLE_VALUE) CloseHandle(f);
  return n;
}
static void picture_bring(const wchar_t *stick)
{
  static wchar_t from[340], to[340], half[340];
  static int told;
  wsprintfW(half, L"%scar.new", g_data);
  for (int day = 0; day < 2; day++) {
    wsprintfW(from, L"%s\\%s", stick, day ? L"car-day.png" : L"car.png");
    wsprintfW(to, L"%s%s", g_data, day ? L"car-day.png" : L"car.png");
    DWORD n = size_of(from);
    if (!n || n > 4 << 20 || n == size_of(to)) continue;
    DeleteFileW(half);
    int ok = bring(from, half, g_data) && size_of(half) == n;      /* whole, even if the stick is pulled out */
    if (ok) { DeleteFileW(to); ok = MoveFileW(half, to); }
    if (ok || !told) LOG("[stick] the picture of the car, %u bytes: %s", n, ok ? "kept" : "could not be kept");
    if (!ok) told = 1;
  }
}
static void picture_look(void) { static wchar_t name[340]; wsprintfW(name, L"%scar.png", g_data); own_picture = size_of(name) != 0; }

static void stick_look(void)
{
  static wchar_t stick[300];
  static WIN32_FIND_DATAW s;
  HANDLE h = FindFirstFileW(L"\\UH*", &s);
  if (h != INVALID_HANDLE_VALUE) {
    do {
      if (!(s.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) continue;
      wsprintfW(stick, L"\\%s\\%s", s.cFileName, APP_FOLDER);
      if (ihu_file_exists(stick)) picture_bring(stick);
    } while (FindNextFileW(h, &s));
    FindClose(h);
  }
  picture_look();
}

static DWORD picture_thread(void *unused)
{
  (void)unused;
  touch_stack(6);
  picture_look();
  for (;; Sleep(5000)) if (carplay_live <= 0) stick_look();      /* not while CarPlay runs: a stick takes seconds */
  return 0;
}
void picture_run(void) { thread_start("picture", picture_thread, 0, 0, 251); }

static LONG on_crash(void **info) { (void)info; display_crashed(); return 0; }      /* the driver display is the car's again. EXCEPTION_CONTINUE_SEARCH */

void first_start(void)
{
  HANDLE core = LoadLibraryW(L"coredll.dll");
  void *(*fast)(void *, const void *, size_t) = core ? GetProcAddressW(core, L"memcpy") : 0;
  void *(*handler)(DWORD, void *) = core ? GetProcAddressW(core, L"AddVectoredExceptionHandler") : 0;
  if (fast) copy_fast = fast;
  if (handler) handler(1, on_crash);
}

/* ---- small things ---- */
__attribute__((noinline)) void touch_stack(int pages)
{
  char page[3800];
  page[0] = page[3799] = (char)pages;
  __asm__ volatile("" : : "r"(page) : "memory");       /* or the compiler keeps only the two bytes */
  if (pages > 1) touch_stack(pages - 1);
  __asm__ volatile("" : : "r"(page) : "memory");       /* not a tail call */
}

void *(*copy_fast)(void *, const void *, size_t) = memcpy;

HANDLE thread_start(const char *name, DWORD (*fn)(void *), void *arg, DWORD stack, int priority)
{
  DWORD id = 0;
  HANDLE th = CreateThread(0, stack, fn, arg, stack ? 0x10000 /* STACK_SIZE_PARAM_IS_A_RESERVATION */ : 0, &id);
  if (!th) { LOGE("[thread] %s cannot be started, error %u", name, GetLastError()); return 0; }
  static int (*set)(HANDLE, int);
  if (!set) { HANDLE core = LoadLibraryW(L"coredll.dll"); if (core) set = GetProcAddressW(core, L"CeSetThreadPriority"); }
  int ok = priority != 251 && set ? set(th, priority) : 1;
  LOGD("[thread] %s: %x, priority %d%s", name, id, priority, ok ? "" : " refused");
  return th;
}

HANDLE dll_load(const char *name)
{
  wchar_t w[80];
  int i = 0;
  for (; name[i] && i < 79; i++) w[i] = (wchar_t)name[i];
  w[i] = 0;
  HANDLE h = LoadLibraryW(w);
  if (h) LOGD("[dll] %s loaded", name); else LOGE("[dll] %s cannot be loaded, error %u", name, GetLastError());
  return h;
}

void *dll_function(HANDLE dll, const char *name)
{
  wchar_t w[220];
  int i = 0;
  if (!dll) return 0;
  for (; name[i] && i < 219; i++) w[i] = (wchar_t)name[i];
  w[i] = 0;
  void *p = GetProcAddressW(dll, w);
  if (!p) LOGE("[dll] there is no %s", name);
  return p;
}
