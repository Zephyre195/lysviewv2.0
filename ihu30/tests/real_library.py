"""For the map test's story in test_unit.py: the unit's own DipoClient.dll, the very file of an IHU 3.0, runs in an emulator of its own beside
Lysview's. The file is Volvo's and is not here: LYSVIEW_LIB says where it is, and without it the story is left out.

Its own code makes the session, puts the answer to /info together and answers a SETUP; what Lysview has written into its memory runs in between. Stand-ins:
the system, the network, the iPhone, and those parts of the library that need the rest of DiPO.exe (each is named in SKIPPED)."""
import hashlib
import plistlib
import struct

from unicorn import Uc, UC_ARCH_ARM, UC_HOOK_CODE, UC_MODE_ARM
from unicorn.arm_const import *  # noqa: F403

BASE, SIZE, STUBS, HEAP, STACK, BACK, ROOM, CLIENT, SERVER = 0x46FF0000, 0x61000, 0x70000000, 0x20000000, 0x60000000, 0x7F000000, 0x0A000000, 0x814AC0, 0x812D40
CORE = {2: "InitializeCriticalSection", 3: "DeleteCriticalSection", 4: "EnterCriticalSection", 5: "LeaveCriticalSection", 10: "InterlockedIncrement", 11: "InterlockedDecrement", 12: "InterlockedExchange",
        126: "CryptAcquireContextW", 127: "CryptReleaseContext", 130: "CryptDestroyKey", 131: "CryptSetKeyParam", 134: "CryptImportKey", 135: "CryptEncrypt", 492: "CreateThread", 497: "WaitForSingleObject",
        516: "GetLastError", 535: "GetTickCount", 538: "QueryPerformanceCounter", 539: "QueryPerformanceFrequency", 553: "CloseHandle", 1018: "free", 1041: "malloc", 1043: "memcmp", 1044: "memcpy", 1046: "memmove",
        1047: "memset", 1054: "realloc", 1065: "strcmp", 1068: "strlen", 1346: "calloc", 1491: "InterlockedExchangeAdd", 1492: "InterlockedCompareExchange", 1601: "CeGenRandom", 2000: "__rt_sdiv64by64",
        2001: "__rt_srem64by64", 2002: "__rt_udiv64by64", 2003: "__rt_urem64by64", 2005: "__rt_sdiv", 2008: "__rt_udiv"}
# what is not run: { place: (what it gives, why) }
SKIPPED = {0x331E8: (0, "whether something is to be logged"), 0x336A4: (0, "the log"), 0xCF44: (0, "makes the screen's thread queue"), 0xC454: (0, "the screen's settings"), 0xC4D4: (0, "the same"), 0x2F40: (0, "tells DiPO.exe"),
           0x9E48: (0, "the clock's sockets, in the first SETUP"), 0x3800: (1, "the car's model"), 0xC9C4: (0, "the screen's stream"), 0xC81C: (0, "the main stream's key"), 0xAD50: (0, "starts the screen"), 0x3C5DC: (0, "tells DiPO.exe of a port")}
KEYS = {"type": 0x440D0, "uuid": 0x44200, "displays": 0x442C4, "features": 0x44984, "streams": 0x4470C, "streamConnectionID": 0x461A8, "widthPixels": 0x46530, "heightPixels": 0x46518}
SECRET = bytes(range(0x30, 0x40))


def aes(key):
    """AES-128 for one block of 16 bytes"""
    x2 = lambda a: (a << 1 ^ (0x1B if a & 0x80 else 0)) & 0xFF
    box, p, q = [0] * 256, 1, 1
    while True:
        p ^= x2(p); q ^= q << 1; q ^= q << 2; q ^= q << 4; q &= 0xFF; q ^= 9 if q & 0x80 else 0
        rot = lambda n: (q << n | q >> (8 - n)) & 0xFF
        box[p] = q ^ rot(1) ^ rot(2) ^ rot(3) ^ rot(4) ^ 0x63
        if p == 1: break
    box[0] = 0x63
    w, r = [list(key[i:i + 4]) for i in range(0, 16, 4)], 1
    for i in range(4, 44):
        t = list(w[i - 1])
        if not i % 4: t = [box[b] for b in t[1:] + t[:1]]; t[0] ^= r; r = x2(r)
        w.append([a ^ b for a, b in zip(w[i - 4], t)])

    def block(b):
        s = [a ^ k for a, k in zip(b, sum(w[:4], []))]
        for n in range(1, 11):
            s = [box[s[(i + 4 * (i % 4)) % 16]] for i in range(16)]
            if n < 10: s = [x2(s[c + i]) ^ x2(s[c + (i + 1) % 4]) ^ s[c + (i + 1) % 4] ^ s[c + (i + 2) % 4] ^ s[c + (i + 3) % 4] for c in range(0, 16, 4) for i in range(4)]
            s = [a ^ k for a, k in zip(s, sum(w[4 * n:4 * n + 4], []))]
        return bytes(s)
    return block


assert aes(bytes(range(16)))(bytes(i * 17 for i in range(16))).hex() == "69c4e0d86a7b0430d8cdb78070b4c55a"      # FIPS 197


class Library:
    def __init__(lib, path):
        lib.uc = uc = Uc(UC_ARCH_ARM, UC_MODE_ARM)
        uc.ctl_set_cpu_model(UC_CPU_ARM_CORTEX_A9)
        for at, n in ((BASE, SIZE), (STUBS, 0x10000), (HEAP, 0x4000000), (STACK, 0x200000), (BACK, 0x1000), (0x810000, 0x10000)): uc.mem_map(at, n)
        lib.heap, lib.sizes, lib.ticks, lib.key, lib.skipped, lib.reached, lib.threads, lib.sockets, lib.dead, lib.ports = HEAP, {}, 5000, None, [], [], [], {}, set(), 50000
        lib.stays, lib.waits, lib.reader = False, False, None      # stays: the iPhone keeps the map's connection open
        lib.connection, lib.fails, lib.rooms, lib.error, lib.killed = None, set(), 0, None, []      # connection: what the iPhone sends to the map's port. None: it does not come
        b = open(path, "rb").read(); pe = struct.unpack_from("<I", b, 0x3C)[0]; so = pe + 24 + struct.unpack_from("<H", b, pe + 20)[0]; image = bytearray(SIZE)
        for i in range(struct.unpack_from("<H", b, pe + 6)[0]):
            name, _, va, rs, ro = struct.unpack_from("<8sIIII", b, so + 40 * i); image[va:va + rs] = b[ro:ro + rs]
        o, end = (struct.unpack_from("<I", b, pe + 24 + 96 + 8 * 5)[0],) * 2; end += struct.unpack_from("<I", b, pe + 24 + 100 + 8 * 5)[0]
        while o < end:                                  # where it is loaded, its addresses are changed
            page, n = struct.unpack_from("<II", image, o)
            if not n: break
            for k in range(o + 8, o + n, 2):
                v = struct.unpack_from("<H", image, k)[0]
                if v >> 12 == 3: a = page + (v & 0xFFF); struct.pack_into("<I", image, a, struct.unpack_from("<I", image, a)[0] - 0x10000000 + BASE & 0xFFFFFFFF)
            o += n
        lib.names, o = [], struct.unpack_from("<I", b, pe + 24 + 104)[0]
        while struct.unpack_from("<I", image, o + 12)[0]:
            ilt, _, _, dll, iat = struct.unpack_from("<5I", image, o); k = 0
            while (v := struct.unpack_from("<I", image, ilt + 4 * k)[0]):
                n = CORE.get(v & 0xFFFF, "#%d" % (v & 0xFFFF)) if v >> 31 else bytes(image[v + 2:v + 60]).split(b"\0")[0].decode()
                struct.pack_into("<I", image, iat + 4 * k, STUBS + 4 * len(lib.names)); lib.names.append(n); k += 1
            o += 20
        uc.mem_write(BASE, bytes(image)); uc.mem_write(STUBS, b"\x1e\xff\x2f\xe1" * len(lib.names))      # bx lr
        lib.image = bytes(image)
        uc.hook_add(UC_HOOK_CODE, lib.on_system, begin=STUBS, end=STUBS + 0xFFFF)
        for at in SKIPPED: uc.hook_add(UC_HOOK_CODE, lib.on_skipped, begin=BASE + at, end=BASE + at)
        for at in (0x3D08C, 0x3D534, 0xC528): uc.hook_add(UC_HOOK_CODE, lib.on_client, begin=BASE + at, end=BASE + at)      # the library's client, which asks DiPO.exe
        for at in (0x12AF8, 0x12B5C, 0x120B4): uc.hook_add(UC_HOOK_CODE, lib.on_count, begin=BASE + at, end=BASE + at)
        lib.conn = lib.alloc(0x400); lib.new_server()

    def no_server(lib): lib.put(CLIENT, 0, 0); lib.x = 0

    def new_server(lib):
        """as the library sets itself up for an iPhone"""
        lib.put(CLIENT, SERVER, 0); lib.uc.mem_write(SERVER, b"\0" * 0x200); lib.put(SERVER + 0x10, CLIENT); lib.put(SERVER + 0x1C, BASE + 0x3C8E0, 0, BASE + 0x3F704, BASE + 0x3C834); lib.put(BASE + 0x5A0D4, CLIENT); lib.x = 0

    # ---- its memory ----
    def get(lib, a): return struct.unpack("<I", lib.uc.mem_read(a, 4))[0]
    def put(lib, a, *v): lib.uc.mem_write(a, struct.pack("<%dI" % len(v), *[x & 0xFFFFFFFF for x in v]))
    def text(lib, a): return bytes(lib.uc.mem_read(a, 200)).split(b"\0")[0]
    def alloc(lib, n): a, lib.heap = lib.heap, lib.heap + (n + 15 & ~7); lib.sizes[a] = n; lib.uc.mem_write(a, b"\0" * n); return a
    def has(lib, a, n): return any(at <= a and a + n <= end + 1 for at, end, _ in lib.uc.mem_regions())

    def room(lib, n):
        """VirtualAllocEx"""
        if "room" in lib.fails: return 0
        at = ROOM + 0x1000000 * lib.rooms; lib.rooms += 1; lib.uc.mem_map(at, n + 0xFFF & ~0xFFF); return at

    # ---- the system ----
    def arg(lib, i): return lib.uc.reg_read(UC_ARM_REG_R0 + i) if i < 4 else lib.get(lib.uc.reg_read(UC_ARM_REG_SP) + 4 * (i - 4))

    def back(lib, r=0, high=None):
        uc = lib.uc; uc.reg_write(UC_ARM_REG_R0, r & 0xFFFFFFFF)
        if high is not None: uc.reg_write(UC_ARM_REG_R1, high & 0xFFFFFFFF)
        lr = uc.reg_read(UC_ARM_REG_LR); uc.reg_write(UC_ARM_REG_CPSR, uc.reg_read(UC_ARM_REG_CPSR) & ~0x20 | (lr & 1) << 5); uc.reg_write(UC_ARM_REG_PC, lr)

    def on_skipped(lib, _uc, at, _size, _): lib.skipped.append(at - BASE); lib.back(SKIPPED[at - BASE][0])

    def on_count(lib, _uc, at, _size, _):
        if lib.arg(0) == SERVER: lib.back(SERVER)       # the server is no whole object here

    def on_client(lib, uc, at, _size, _):
        r = [uc.reg_read(UC_ARM_REG_R0 + i) for i in range(13)]; at -= BASE
        if at == 0xC528: lib.put(r[1], 0); return lib.back(lib.screen)
        lib.reached.append((at, r[:4], r[4:12], uc.reg_read(UC_ARM_REG_SP), uc.reg_read(UC_ARM_REG_LR)))
        if at == 0x3D08C: lib.put(r[3], 0xFFFFE5C6)
        lib.back(0)

    def on_system(lib, uc, at, _size, _):
        n = lib.names[(at - STUBS) // 4]; a = [lib.arg(i) for i in range(4)]; r = high = None
        try: r = lib.system(n, a, uc)
        except Exception as e: lib.error = "%s: %r" % (n, e); uc.emu_stop(); return
        if isinstance(r, tuple): r, high = r
        lib.back(r or 0, high)

    def system(lib, n, a, uc):
        s = lambda v: v - (1 << 32) if v >> 31 else v
        if n in ("malloc", "calloc"): return lib.alloc(a[0] * (a[1] if n == "calloc" else 1))
        if n == "realloc": new = lib.alloc(a[1]); a[0] and uc.mem_write(new, bytes(uc.mem_read(a[0], min(a[1], lib.sizes[a[0]])))); return new
        if n in ("free", "InitializeCriticalSection", "DeleteCriticalSection", "EnterCriticalSection", "LeaveCriticalSection"): return 0
        if n in ("memcpy", "memmove"): uc.mem_write(a[0], bytes(uc.mem_read(a[1], a[2]))); return a[0]
        if n == "memset": uc.mem_write(a[0], bytes([a[1] & 0xFF]) * a[2]); return a[0]
        if n == "memcmp": x, y = bytes(uc.mem_read(a[0], a[2])), bytes(uc.mem_read(a[1], a[2])); return (x > y) - (x < y)
        if n == "strlen": return len(lib.text(a[0]))
        if n == "strcmp": x, y = lib.text(a[0]), lib.text(a[1]); return (x > y) - (x < y)
        if n.startswith("Interlocked"):
            v = lib.get(a[0]); new = {"InterlockedIncrement": v + 1, "InterlockedDecrement": v - 1, "InterlockedExchange": a[1], "InterlockedExchangeAdd": v + a[1], "InterlockedCompareExchange": a[1] if v == a[2] else v}[n]
            lib.put(a[0], new); return new if n in ("InterlockedIncrement", "InterlockedDecrement") else v
        if n == "__rt_udiv": return a[1] // a[0], a[1] % a[0]
        if n == "__rt_sdiv": q = int(s(a[1]) / s(a[0])); return q, s(a[1]) - q * s(a[0])
        if n.endswith("64by64"):
            x, y = a[1] << 32 | a[0], a[3] << 32 | a[2]; assert y and "s" != n[5], (n, x, y)      # the pair in r2, r3 divides
            q = x // y if "div" in n else x % y; return q & 0xFFFFFFFF, q >> 32
        if n in ("GetTickCount", "timeGetTime"): lib.ticks += 7; return lib.ticks
        if n == "QueryPerformanceFrequency": lib.put(a[0], 1000000, 0); return 1, 0
        if n == "QueryPerformanceCounter": lib.ticks += 1; lib.put(a[0], lib.ticks * 1000, 0); return 1, 0
        if n == "CeGenRandom": uc.mem_write(a[1], b"\x5a" * a[0]); return 1
        if n == "GetLastError": return 5
        # AES. "aes": no provider for it
        if n == "CryptAcquireContextW": lib.put(a[0], 0x111); return int("aes" not in lib.fails)
        if n == "CryptImportKey": blob = bytes(uc.mem_read(a[1], a[2])); lib.key = blob[12:28]; lib.put(lib.arg(5), 0x222); return 1
        if n in ("CryptSetKeyParam",): return 1
        if n in ("CryptDestroyKey", "CryptReleaseContext"): lib.killed.append(n); return 1
        if n == "CryptEncrypt": at = lib.arg(4); uc.mem_write(at, aes(lib.key)(bytes(uc.mem_read(at, 16)))); return 1
        # the network. "listen": no port to be had
        if n == "socket": lib.ports += 1; lib.sockets[lib.ports] = b""; return 0xFFFFFFFF if "listen" in lib.fails else lib.ports
        if n in ("setsockopt", "bind", "listen", "ioctlsocket", "WSAEventSelect"): assert a[0] in lib.sockets, a[0]; return 0
        if n in ("htons", "ntohs"): return (a[0] & 0xFF) << 8 | a[0] >> 8 & 0xFF
        if n in ("htonl", "ntohl"): return int.from_bytes(a[0].to_bytes(4, "little"), "big")
        if n == "getsockname": uc.mem_write(a[1], struct.pack("<H", 2) + struct.pack(">H", a[0])); return 0
        if n == "closesocket": lib.sockets.pop(a[0]); lib.dead.add(a[0]); return 0
        if n == "accept":
            if a[0] not in lib.sockets or lib.connection is None: return 0xFFFFFFFF
            lib.ports += 1; lib.sockets[lib.ports] = lib.connection; return lib.ports
        if n == "select":
            assert lib.get(a[1]) == 1
            if lib.stays and lib.sockets.get(lib.get(a[1] + 4)) == b"": lib.waits = True; uc.emu_stop(); return 0      # nothing has come: it goes on in more()
            return 1
        if n == "recv":
            if a[0] not in lib.sockets: return 0xFFFFFFFF
            d = lib.sockets[a[0]][:min(a[2], 1000)]; lib.sockets[a[0]] = lib.sockets[a[0]][len(d):]; uc.mem_write(a[1], d); return len(d)      # in pieces; 0 at its end
        if n == "CreateThread": lib.threads.append((lib.arg(2), lib.arg(3))); return 0 if "thread" in lib.fails else 0x7700 + len(lib.threads)
        if n == "WaitForSingleObject": return 0x102 if "wait" in lib.fails else 0
        if n == "CloseHandle": return 1
        raise NotImplementedError(n)

    # ---- running it ----
    def run(lib, at, until, sp, **regs):
        uc = lib.uc; lib.error = None; uc.reg_write(UC_ARM_REG_SP, sp); uc.reg_write(UC_ARM_REG_LR, until)
        for i in range(13): uc.reg_write(UC_ARM_REG_R0 + i, regs.get("r%d" % i, 0xDEAD0000 + i))
        uc.emu_start(at, until, count=50000000)
        if lib.error: raise AssertionError(lib.error)
        assert uc.reg_read(UC_ARM_REG_PC) == until, "it ended at %x" % uc.reg_read(UC_ARM_REG_PC)
        assert uc.reg_read(UC_ARM_REG_SP) == sp, "the stack is %x, was %x" % (uc.reg_read(UC_ARM_REG_SP), sp)
        return uc.reg_read(UC_ARM_REG_R0)

    def call(lib, at, *a, sp=STACK + 0x100000):
        for i, v in enumerate(a[4:]): lib.put(sp + 4 * i, v)
        return lib.run(BASE + at if at < SIZE else at, BACK, sp, **{"r%d" % i: v for i, v in enumerate(a[:4])})

    def string(lib, t): c = lib.alloc(len(t) + 1); lib.uc.mem_write(c, t.encode() + b"\0"); return lib.call(0x125A4, 0, c, 0x08000100, sp=STACK + 0x180000)

    def dict(lib, d):
        on = {"sp": STACK + 0x180000}; r = lib.call(0x123D4, 0, 0, BASE + 0x471A0, BASE + 0x471B8, **on)
        for k, v in d.items():
            k = BASE + KEYS[k] if k in KEYS else lib.string(k)
            if isinstance(v, int): lib.call(0x1A59C, r, k, v & 0xFFFFFFFF, v >> 32, **on)
            elif isinstance(v, list):
                l = lib.call(0x1210C, 0, 0, BASE + 0x47178, **on)
                for x in v: lib.call(0x1217C, l, lib.dict(x), **on)
                lib.call(0x12444, r, k, l, **on)
            else: lib.call(0x12444, r, k, lib.string(v), **on)
        return r

    def read(lib, d):
        """what the library makes of it for the iPhone"""
        x = lib.call(0x1281C, 0, d, 200, 0, 0); return plistlib.loads(bytes(lib.uc.mem_read(lib.call(0x12240, x), lib.call(0x12218, x))))

    # ---- an iPhone ----
    def connect(lib):
        """AirPlayReceiverSessionCreate, 0x9BA4"""
        given, peer, out = lib.alloc(0x200), lib.alloc(0x1C), lib.alloc(4); lib.uc.mem_write(peer, struct.pack("<H", 23)); lib.put(given, SERVER, 0, peer)
        r = lib.call(0x9BA4, out, given); assert r == 0, hex(r); lib.x = lib.get(out); lib.uc.mem_write(lib.x + 0xD4, SECRET); lib.put(lib.conn + 0x1E4, lib.x); return lib.x

    def info(lib):
        """the two pieces of the /info answer, 0x4908, that ask for the displays and the modes, one after the other, as they stand there"""
        lib.reached.clear(); lib.screen = lib.dict({"uuid": "main", "widthPixels": 748}); r = lib.call(0x123D4, 0, 0, BASE + 0x471A0, BASE + 0x471B8); sp, err = STACK + 0x100000, lib.alloc(4)
        for at, until in ((0x4A74, 0x4AB4), (0x4E2C, 0x4E6C)): lib.put(sp, 0, 0, 0, 0); lib.run(BASE + at, BASE + until, sp, r5=r, r8=lib.x, r11=err)
        return lib.read(r)

    def setup(lib, request):
        """from where the library's server, 0x11128, calls the session's SETUP, 0xB94C, to where that has answered"""
        lib.reached.clear(); sp = STACK + 0x100000; lib.put(sp + 0x10, 0); assert lib.run(BASE + 0x11500, BASE + 0x11510, sp, r6=lib.conn, r7=lib.dict(request)) == 0
        return lib.read(lib.get(sp + 0x10))

    def read_map(lib):
        """the reader's thread, from its start to its end, or to where it waits for more"""
        fn, given = lib.threads[-1]; lib.reader = None; uc = lib.uc; uc.reg_write(UC_ARM_REG_SP, STACK + 0x40000 - 64); uc.reg_write(UC_ARM_REG_LR, BACK); uc.reg_write(UC_ARM_REG_R0, given); lib.goes_on(fn)

    def goes_on(lib, at):
        uc = lib.uc; lib.error, lib.waits = None, False; uc.emu_start(at, BACK, count=500000000)
        if lib.error: raise AssertionError(lib.error)
        lib.reader = (uc.context_save(), uc.reg_read(UC_ARM_REG_LR)) if lib.waits else None
        assert lib.waits or uc.reg_read(UC_ARM_REG_PC) == BACK, "it ended at %x" % uc.reg_read(UC_ARM_REG_PC)

    def more(lib, data):
        """the iPhone sends more, or closes the connection: b"" """
        assert lib.reader, "nobody reads"; ctx, at = lib.reader; lib.sockets[max(lib.sockets)] += data; lib.stays = bool(data); lib.uc.context_restore(ctx); lib.uc.reg_write(UC_ARM_REG_R0, 0); lib.goes_on(at)

    def sends(lib, stream, *pieces):
        """what an iPhone sends for a stream: { length, kind }, 128 bytes, and pictures encrypted with AES in counter mode"""
        key, iv = [hashlib.sha512(b"AirPlayStream%s%d" % (k, stream) + SECRET).digest()[:16] for k in (b"Key", b"IV")]; block, n, spare, out = aes(key), int.from_bytes(iv, "big"), b"", b""
        for kind, data in pieces:
            if kind == 0:
                while len(spare) < len(data): spare += block((n % (1 << 128)).to_bytes(16, "big")); n += 1
                data, spare = bytes(x ^ y for x, y in zip(data, spare)), spare[len(data):]
            out += struct.pack("<IB", len(data), kind).ljust(128, b"\x33") + data
        return out
