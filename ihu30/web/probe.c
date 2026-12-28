/* probe.c - why a page does not open: looks the site up, connects and begins a secure connection, each step without Qt, and says how
 * far it came and with which error. No address or name goes into the log, and nothing but the handshake is sent. */
#include <ihu/ihu.h>
#include "../view/util.h"

void web_log(const char *f, ...);
#define LOG(...) web_log(__VA_ARGS__)
typedef struct { char *name, **more; short type, length; char **at; } hostent;
static char site[256];
static volatile int busy;

static void *fn(HANDLE m, const wchar_t *name) { return m ? (void *)GetProcAddressW(m, name) : 0; }

static void secure(u32 s)
{
  HANDLE ssl = LoadLibraryW(L"ssleay32.dll"), eay = LoadLibraryW(L"libeay32.dll");
  int (*init)(void) = fn(ssl, L"SSL_library_init"), (*set_fd)(void *, int) = fn(ssl, L"SSL_set_fd"), (*go)(void *) = fn(ssl, L"SSL_connect"), (*why)(const void *, int) = fn(ssl, L"SSL_get_error");
  const void *(*method)(void) = fn(ssl, L"SSLv23_client_method");
  void *(*ctx_new)(const void *) = fn(ssl, L"SSL_CTX_new"), *(*ssl_new)(void *) = fn(ssl, L"SSL_new");
  long (*ctrl)(void *, int, long, void *) = fn(ssl, L"SSL_ctrl");
  void (*ssl_free)(void *) = fn(ssl, L"SSL_free"), (*ctx_free)(void *) = fn(ssl, L"SSL_CTX_free");
  const char *(*version)(const void *) = fn(ssl, L"SSL_get_version");
  unsigned long (*error)(void) = fn(eay, L"ERR_get_error");
  if (!init || !set_fd || !go || !why || !method || !ctx_new || !ssl_new || !ctrl || !ssl_free || !ctx_free || !version || !error) { LOG("check: no OpenSSL, %d %d", !!ssl, !!eay); return; }
  init();
  while (error()) {}
  void *ctx = ctx_new(method()), *c = ctx ? ssl_new(ctx) : 0;
  if (!c) LOG("check: encryption cannot begin, error %x", (u32)error());
  else {
    DWORD t = GetTickCount();
    set_fd(c, (int)s);
    ctrl(c, 55, 0, site);                              /* SSL_CTRL_SET_TLSEXT_HOSTNAME */
    int r = go(c), e = r == 1 ? 0 : why(c, r);
    LOG("check: encryption %s, %s, kind %d, error %x, after %u ms", r == 1 ? "works" : "FAILS", version(c), e, (u32)error(), GetTickCount() - t);
    ssl_free(c);
  }
  if (ctx) ctx_free(ctx);
}

static DWORD probe_thread(void *unused)
{
  HANDLE m = LoadLibraryW(L"ws2.dll");
  int (*start)(WORD, void *) = fn(m, L"WSAStartup"), (*last)(void) = fn(m, L"WSAGetLastError"), (*join)(u32, const void *, int) = fn(m, L"connect"), (*close)(u32) = fn(m, L"closesocket");
  u32 (*sock)(int, int, int) = fn(m, L"socket");
  hostent *(*find)(const char *) = fn(m, L"gethostbyname");
  static u32 data[128], at[4];
  int n = 0;
  (void)unused;
  if (!start || !last || !join || !close || !sock || !find) { LOG("check: no Winsock"); busy = 0; return 0; }
  int e = start(0x0202, data);
  DWORD t = GetTickCount();
  hostent *h = find(site);
  if (!h) e = last();
  for (; h && n < 4 && h->at[n]; n++) memcpy(&at[n], h->at[n], 4);      /* the answer is this thread's only until its next question */
  LOG("check: looked up, %d addresses, error %d, after %u ms", n, h ? 0 : e, GetTickCount() - t);
  for (int i = 0, done = 0; i < n && !done; i++) {
    struct { u16 family, port; u32 at, zero[2]; } to = { 2, 0xBB01, at[i], { 0, 0 } };      /* port 443 */
    u32 s = sock(2, 1, 6);
    t = GetTickCount();
    int r = s == ~0u ? -1 : join(s, &to, sizeof to);
    e = r ? last() : 0;
    LOG("check: address %d %s, error %d, after %u ms", i + 1, r ? "FAILS" : "is reached", e, GetTickCount() - t);
    if (!r) { secure(s); done = 1; }
    if (s != ~0u) close(s);
  }
  busy = 0;
  return 0;
}

void probe(const char *host, const char *what)
{
  static int times;
  if (busy || times >= 7) return;
  times++; busy = 1;
  LOG("check of %s", what);
  fmt(site, sizeof site, "%s", host);
  HANDLE t = CreateThread(0, 0, (void *)probe_thread, 0, 0, 0);
  if (t) CloseHandle(t); else busy = 0;
}
