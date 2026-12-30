/* dim.c - our picture on the driver display, in place of the car's map.
 *
 * The display reads its picture from two addresses that its driver keeps in two registers. The navigation goes on drawing at
 * the car's two addresses, so we do not draw there: we point the registers at pictures of our own and put the car's addresses
 * back at the end. The one thing that must never happen is that the display is left reading memory that is ours no more. So:
 * - "ours may be shown" is set before the first write of ours, and cleared only once the car's addresses are known to be back;
 * - our memory is given back only after that, and not at all if the car's addresses could not be put back;
 * - a note on the disk says what to put back, should the program be ended by force. */
#include "unit.h"

enum { WIDTH = 640, HEIGHT = 480, DOTS = WIDTH * HEIGHT, PICTURE_BYTES = DOTS * 4 };
enum { CAR_ALIGN = 16, OWN_ALIGN = 64 };
enum { CHANGE_MS = 20, THREE_PICTURES_MS = 60, CRASH_PAUSE_MS = 3000, TAKEN_BACK_MOST = 10 };
enum { MAP_SURFACE = 1 };                              /* the library's number for the driver display's map */
enum { REG_PLANE0 = 0x19E, REG_PLANE_STEP = 0x16, PLANES = 8, REG_PLANES_SHOWN = 0x274 };
enum { FIELD_PLANE = 0x08 / 4, FIELD_WIDTH = 0x18 / 4, FIELD_HEIGHT = 0x1C / 4, FIELD_FIRST = 0x20 / 4, FIELD_SECOND = 0x24 / 4 };
enum { MEMORY_THERE = 0x1000, MEMORY_WRITE = 0x04, MEMORY_RUN_WRITE = 0x40, MEMORY_KIND = 0xFF, MEMORY_GUARD = 0x100 };
#define DRIVER_IS_VERSION 0x12090003u
#define DRIVER_READ 0x8000000Cu
#define DRIVER_WRITE 0x80000008u
#define WHOLE_VALUE 0xFFFFFFFFu
#define REFUSED 0xFFFFFFFFu                            /* in place of a value: the driver did not let us read it. No address is that */
#define BLACK 0xFF000000u

/* ---- the driver ---- */
static HANDLE driver;                                  /* 0: not open. Once open it stays so */

/* What is needed to give the display back. It is also the note on the disk, as it is. */
static struct { u32 own[2], car[2], first_register; } note;

static _Atomic int ours_may_show;                      /* set and cleared on the map's thread only; dim_crash reads it */
static _Atomic u32 crashed_at;                         /* when dim_crash last ran; 0: never */

static int driver_call(DWORD code, void *in, DWORD in_bytes, void *out, DWORD out_bytes)
{
    DWORD got = 0;
    return DeviceIoControl(driver, code, in, in_bytes, out, out_bytes, &got, 0) != 0;
}

static int driver_ready(void)
{
    static wchar_t version[] = L"11.37";
    HANDLE h;

    if (driver) return 1;
    h = CreateFileW(L"DTD1:", GENERIC_READ | GENERIC_WRITE, 0, 0, OPEN_EXISTING, 0, 0);
    if (h == INVALID_HANDLE_VALUE) return 0;
    driver = h;
    if (driver_call(DRIVER_IS_VERSION, version, sizeof version, 0, 0)) return 1;
    driver = 0;
    CloseHandle(h);
    return 0;
}

static u32 register_read(u32 number)                   /* or REFUSED */
{
    u32 value = 0;
    return driver_call(DRIVER_READ, &number, sizeof number, &value, sizeof value) ? value : REFUSED;
}

static void addresses_read(u32 first_register, u32 at[2])
{
    at[0] = register_read(first_register);
    at[1] = register_read(first_register + 1);
}

static int addresses_write(u32 first, u32 second)      /* in one call, so that the display never sees one of each */
{
    u32 in[] = { 2, note.first_register, first, WHOLE_VALUE, note.first_register + 1, second, WHOLE_VALUE };
    return driver_call(DRIVER_WRITE, in, sizeof in, 0, 0);
}

static int car_show(void) { return addresses_write(note.car[0], note.car[1]); }

static int is_own(u32 address) { return address && (address == note.own[0] || address == note.own[1]); }

static int is_unknown(u32 address) { return !address || address == REFUSED; }

/* For a note of an earlier run, whose addresses may be out of date: stricter than dim_close is with pictures of this run. We only
 * ever write one address to both. Two different ones are the car's, even if its memory now lies where ours was. */
static int old_may_show(const u32 at[2])
{
    int refused0 = at[0] == REFUSED, refused1 = at[1] == REFUSED;
    return (refused0 || is_own(at[0])) && (refused1 || is_own(at[1])) && (refused0 || refused1 || at[0] == at[1]);
}

static int apart(u32 a, u32 b) { return (a > b ? a - b : b - a) >= PICTURE_BYTES; }

static int car_is_real(void)
{
    const u32 *car = note.car;
    return car[0] && car[1] && !((car[0] | car[1]) % CAR_ALIGN) && apart(car[0], car[1]);
}

/* ---- the note ---- */
static int note_there;                                 /* 1: we have written one, or tried to */

static const wchar_t *note_path(void)
{
    static wchar_t path[300];
    wsprintfW(path, L"%sdim-own", g_data);
    return path;
}

static int note_write(void)
{
    DWORD put = 0;
    int ok;
    HANDLE h = CreateFileW(note_path(), GENERIC_WRITE, 0, 0, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, 0);

    if (h == INVALID_HANDLE_VALUE) return 0;
    note_there = 1;
    ok = WriteFile(h, &note, sizeof note, &put, 0) && put == sizeof note && FlushFileBuffers(h);
    return CloseHandle(h) && ok;
}

/* ---- the libraries ---- */
static struct {
    void (*primary_make)(void *), (*primary_end)(void *);
    int (*primary_open)(void *, int surface, int zero);
    int (*width)(void *), (*height)(void *);
    u32 (*address)(void *);
    void *(*surface_new)(int width, int height, void *info);
    int (*surface_delete)(void *);
    void (*window_make)(void *), (*window_end)(void *);
    int (*window_open)(void *, u32 physical, u32 bytes, u32 *address);
    DWORD (*memory_query)(const void *at, void *info, DWORD bytes);
} lib;

/* The library's own objects, far larger than in the version we know (0xD4, 0x2C and 24 bytes): another may write more. */
#define ROOMY __attribute__((aligned(16)))
static u32 primary[512] ROOMY, window_object[2][256] ROOMY, surface_info[256] ROOMY;

#define FIND(f, dll, name) ((lib.f = (__typeof__(lib.f))dll_function(dll, name)) != 0)

static int libraries_ready(void)
{
    static HANDLE graphics, core;
    static int ready;

    if (ready) return 1;
    if (!graphics) graphics = dll_load("GraphicsLib.dll");
    if (!core) core = dll_load("coredll.dll");
    ready = graphics && core
        && FIND(primary_make, graphics, "??0NPrimarySurface@@QAA@XZ")
        && FIND(primary_end, graphics, "??1NPrimarySurface@@UAA@XZ")
        && FIND(primary_open, graphics, "?Open@NPrimarySurface@@QAAHHH@Z")
        && FIND(width, graphics, "?GetWidth@NSurface@@QAAHXZ")
        && FIND(height, graphics, "?GetHeight@NSurface@@QAAHXZ")
        && FIND(address, graphics, "?GetCurrent3DRenderAddress@NSurface@@QAAKXZ")
        && FIND(surface_new, graphics, "NGFX_CreatePixmapSurface")
        && FIND(surface_delete, graphics, "NGFX_DeletePixmapSurface")
        && FIND(window_make, graphics, "??0NUGMAccess@@QAA@XZ")
        && FIND(window_end, graphics, "??1NUGMAccess@@UAA@XZ")
        && FIND(window_open, graphics, "?Open@NUGMAccess@@QAAHKKPAK@Z")
        && FIND(memory_query, core, "VirtualQuery");
    return ready;
}

/* ---- our two pictures ---- */
static struct { void *surface, *window; u32 *dots; } picture[2];      /* 0: not there */
static int next;                                       /* the one to draw in: the display does not read it */
static u32 last;                                       /* the address shown last; 0: none since dim_open */
static u32 changed_at;                                 /* when the display was last told to change */
static int taken_back;                                 /* how often the car's addresses were there again */
static u32 crash_known;                                /* crashed_at as it was before the last picture was shown */
static int put_back_failed;                            /* 1: it is in the log already, as dim_close may try again every second */
static int repairing;                                  /* 1: dim_repair could not write, so what may be shown is an earlier run's */

static void give_back(void)
{
    int i;

    for (i = 0; i < 2; i++) {
        if (picture[i].window) lib.window_end(picture[i].window);
        if (picture[i].surface) lib.surface_delete(picture[i].surface);
    }
    memset(picture, 0, sizeof picture);
    if (note_there && !DeleteFileW(note_path())) LOGE("[dim] the note cannot be deleted: %u", (u32)GetLastError());
    note_there = 0;
}

static int writable(u32 start)                         /* all of a picture; it may be made of several ranges */
{
    struct { u32 base, allocation, protection_then, bytes, state, protection, type; } m;
    u32 at = start, end, kind;

    while (at - start < PICTURE_BYTES) {
        if (!lib.memory_query((const void *)at, &m, sizeof m)) return 0;
        kind = m.protection & MEMORY_KIND;
        if (m.state != MEMORY_THERE || (m.protection & MEMORY_GUARD)) return 0;
        if (kind != MEMORY_WRITE && kind != MEMORY_RUN_WRITE) return 0;
        end = m.base + m.bytes;
        if (end <= at) return 0;                       /* no way forward: never loop on an odd answer */
        at = end;
    }
    return 1;
}

/* These two return why it cannot be done, or 0 */
static const char *car_find(void)
{
    u32 at[PLANES][2], w = 0, h = 0, plane = 0;
    int i, opened, fits = 0, found = 0;

    memset(primary, 0, sizeof primary);
    lib.primary_make(primary);
    opened = lib.primary_open(primary, MAP_SURFACE, 0) == 1;
    if (opened) {
        plane = primary[FIELD_PLANE];
        w = primary[FIELD_WIDTH];
        h = primary[FIELD_HEIGHT];
        note.car[0] = primary[FIELD_FIRST];
        note.car[1] = primary[FIELD_SECOND];
        fits = w == WIDTH && h == HEIGHT && lib.width(primary) == WIDTH && lib.height(primary) == HEIGHT;
    }
    lib.primary_end(primary);                          /* before the registers are read, so that we see what it leaves behind */
    if (!opened) return "the car's map cannot be opened";
    LOG("[dim] the car's map: %u x %u at %x and %x, plane %u to the library", w, h, note.car[0], note.car[1], plane);
    if (!fits) return "the car's map is not 640 x 480";
    if (!car_is_real()) return "the car's addresses are not right";

    for (i = 0; i < PLANES; i++) {
        u32 first_register = REG_PLANE0 + i * REG_PLANE_STEP;
        addresses_read(first_register, at[i]);
        if (at[i][0] != note.car[0] || at[i][1] != note.car[1]) continue;
        note.first_register = first_register;
        found++;
    }
    if (found == 1) return 0;
    for (i = 0; i < PLANES; i++) LOG("[dim] plane %d has %x and %x", i, at[i][0], at[i][1]);
    return "not just one plane has the car's addresses";
}

static const char *pictures_make(void)
{
    int i, k;

    for (i = 0; i < 2; i++) {
        picture[i].surface = lib.surface_new(WIDTH, HEIGHT, surface_info);
        if (!picture[i].surface) return "no memory for our pictures";
        note.own[i] = lib.address(picture[i].surface);
        if (!note.own[i] || note.own[i] % OWN_ALIGN) return "a picture of ours has no good address";
    }
    if (!apart(note.own[0], note.own[1])) return "our pictures overlap";
    for (i = 0; i < 2; i++)
        if (!apart(note.own[i], note.car[0]) || !apart(note.own[i], note.car[1])) return "a picture of ours overlaps the car's";

    for (i = 0; i < 2; i++) {
        u32 seen_at = 0;
        memset(window_object[i], 0, sizeof window_object[i]);
        lib.window_make(window_object[i]);
        picture[i].window = window_object[i];
        if (lib.window_open(picture[i].window, note.own[i], PICTURE_BYTES, &seen_at) != 1 || !seen_at) return "a picture of ours cannot be seen";
        if (seen_at % OWN_ALIGN || !writable(seen_at)) return "a picture of ours cannot be written";
        picture[i].dots = (u32 *)seen_at;
        for (k = 0; k < DOTS; k++) picture[i].dots[k] = BLACK;
    }
    return 0;
}

/* ---- what the map uses ---- */
int dim_open(void)
{
    const char *why;

    dim_close();                                       /* tries again, if the car's addresses could not be put back before */
    if (ours_may_show) why = "the display still reads an old picture of ours";     /* note keeps what belongs there: do not touch it */
    else if (!libraries_ready()) why = "a library is not the one we know";
    else if (!driver_ready()) why = "the driver is not there, or not version 11.37";
    else if (!(why = car_find()) && !(why = pictures_make()) && !note_write()) why = "the note cannot be written";
    if (why) {
        LOGE("[dim] no picture on the driver display: %s", why);
        if (!ours_may_show) give_back();
        return 0;
    }
    next = 0;
    last = 0;
    taken_back = 0;
    LOG("[dim] ready: ours at %x and %x, register %x, planes shown %x", note.own[0], note.own[1], note.first_register,
        register_read(REG_PLANES_SHOWN));
    log_sync();
    return 1;
}

u32 *dim_begin(int *row, int *which)
{
    u32 since = GetTickCount() - changed_at;

    if (since < CHANGE_MS) Sleep(CHANGE_MS - since);   /* until then the display may still read this one */
    *row = WIDTH;
    *which = next;
    return picture[next].dots;
}

int dim_end(void)
{
    u32 at[2], address = note.own[next], crash = crashed_at;     /* crashed_at before the clock: a crash from here on is seen below */
    int ok;

    if (!picture[0].dots) return 0;
    if (crash && GetTickCount() - crash < CRASH_PAUSE_MS) return 1;

    addresses_read(note.first_register, at);
    if (crashed_at != crash) return 1;                 /* just now: what was read may be from before it or after it */
    if (!last || at[0] != last || at[1] != last) {
        if (at[0] != note.car[0] || at[1] != note.car[1]) {
            LOGE("[dim] somebody else's addresses are in the registers: %x and %x", at[0], at[1]);
            return 0;
        }
        if (last && crash != crash_known) LOG("[dim] dim_crash had put the car's addresses back: ours again");
        else if (last) {
            taken_back++;
            LOG("[dim] the car's addresses are back in the registers, time %d", taken_back);
            if (taken_back > TAKEN_BACK_MOST) {
                LOGE("[dim] too often: the display is the car's");
                return 0;
            }
        }
    }

    ours_may_show = 1;                                 /* before the write: dim_crash may run right after it */
    ok = addresses_write(address, address);
    if (crashed_at != crash) ok = car_show();          /* dim_crash ran meanwhile, and our write may have undone its own */
    changed_at = GetTickCount();
    if (!ok) {
        LOGE("[dim] the driver did not take the addresses: %u", (u32)GetLastError());
        return 0;
    }
    last = address;
    crash_known = crash;                               /* not crashed_at: one during the write is still to be found next time */
    next = !next;
    return 1;
}

void dim_close(void)
{
    u32 at[2];
    int ours;

    if (ours_may_show) {
        addresses_read(note.first_register, at);
        ours = repairing ? old_may_show(at) : is_unknown(at[0]) || is_unknown(at[1]) || is_own(at[0]) || is_own(at[1]);
        if (ours && !car_show()) {
            /* The display goes on reading our memory, so nobody else may get it. ours_may_show stays, for another try. */
            if (!put_back_failed) LOGE("[dim] the car's addresses cannot be put back: %u", (u32)GetLastError());
            put_back_failed = 1;
            memset(picture, 0, sizeof picture);
            return;
        }
        ours_may_show = 0;
        if (put_back_failed) LOG("[dim] the driver display is the car's again, after all");
        put_back_failed = 0;
        repairing = 0;
        Sleep(THREE_PICTURES_MS);                      /* it reads the old picture to its end */
    }
    give_back();
}

void dim_repair(void)
{
    u32 at[2], plane_at;
    DWORD got = 0;
    int whole;
    HANDLE h = CreateFileW(note_path(), GENERIC_READ, 0, 0, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, 0);

    if (h == INVALID_HANDLE_VALUE) return;
    whole = GetFileSize(h, 0) == sizeof note && ReadFile(h, &note, sizeof note, &got, 0) && got == sizeof note;
    CloseHandle(h);
    if (!DeleteFileW(note_path())) LOGE("[dim] the old note cannot be deleted: %u", (u32)GetLastError());

    plane_at = note.first_register - REG_PLANE0;
    if (!whole || plane_at % REG_PLANE_STEP || plane_at / REG_PLANE_STEP >= PLANES || !car_is_real()) {
        LOGE("[dim] the note of the last run is not whole");
        return;
    }
    if (!driver_ready()) {
        LOGE("[dim] a note of the last run, but the driver is not there, or not version 11.37");
        return;
    }
    addresses_read(note.first_register, at);
    if (!old_may_show(at)) {
        LOG("[dim] a note of the last run, but nothing to put back: the registers hold %x and %x", at[0], at[1]);
        return;
    }
    ours_may_show = 1;                                 /* if the write fails it stays, for dim_close and dim_crash */
    if (car_show()) {
        ours_may_show = 0;
        LOGE("[dim] the last run ended by force: the car's map is back on the driver display (it had %x and %x)", at[0], at[1]);
    } else {
        put_back_failed = 1;
        repairing = 1;
        LOGE("[dim] the last run ended by force, and the car's map cannot be put back yet: %u", (u32)GetLastError());
    }
}

void dim_crash(void)                                   /* on any thread, at any moment: no log, no lock, no wait */
{
    u32 now = GetTickCount();

    crashed_at = now ? now : (u32)-1;                  /* first, so that dim_end sees it after its write */
    if (ours_may_show) car_show();
}
