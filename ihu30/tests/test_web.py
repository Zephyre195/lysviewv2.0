#!/usr/bin/env python3
"""Runs Web.exe, the very file for the unit, in an ARM emulator.

  python build.py ihu30 && python ihu30/tests/test_web.py        needs: pip install "unicorn>=2"

Windows CE, Qt and WebKit are stand-ins, so this shows that the program asks them for the right things, in the order and with the
arguments that Qt 5.1 wants; not what a web page looks like on the unit. Time is made up."""
import io
import os
import random
import struct
import subprocess
import sys
import tempfile

from PIL import Image, ImageChops
from unicorn import Uc, UcError, UC_ARCH_ARM, UC_HOOK_CODE, UC_MODE_THUMB
from unicorn.arm_const import *  # noqa: F403

PKG = os.path.join(os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))), "build", "ihu30", "pkg")
STUBS, HEAP, STACK, BLOCK, BACK = 0x70000000, 0x20000000, 0x60000000, 0x50000000, 0x700FFF00
R = [UC_ARM_REG_R0, UC_ARM_REG_R1, UC_ARM_REG_R2, UC_ARM_REG_R3]
SHOWN, STATE, TEXT, URL, TITLE, LINES, PIXELS = 2336, 2348, 2360, 2364, 3164, 3572, 22772
uc = Uc(UC_ARCH_ARM, UC_MODE_THUMB)
uc.ctl_set_cpu_model(UC_CPU_ARM_CORTEX_A15)
uc.reg_write(UC_ARM_REG_C1_C0_2, uc.reg_read(UC_ARM_REG_C1_C0_2) | (0xF << 20))
uc.reg_write(UC_ARM_REG_FPEXC, 0x40000000)
for at, n in ((STUBS, 0x100000), (HEAP, 0x4000000), (STACK, 0x100000), (BLOCK, 0x500000)): uc.mem_map(at, n)
u32 = lambda a: struct.unpack("<I", uc.mem_read(a, 4))[0]
w32 = lambda a, *v: uc.mem_write(a, struct.pack("<%dI" % len(v), *[x & 0xFFFFFFFF for x in v]))
wput = lambda a, t: uc.mem_write(a, t.encode("utf-16le") + b"\0\0")
heap = HEAP


def alloc(n):
    global heap
    a, heap = heap, heap + (n + 23 & ~7)
    return a


def cstr(a):
    b = b""
    while b"\0" not in b: b += bytes(uc.mem_read(a + len(b), 16))
    return b[:b.index(b"\0")].decode("latin-1")


def wstr(a, n=None):
    out = ""
    while n is None or len(out) < n:
        c = struct.unpack("<H", uc.mem_read(a + 2 * len(out), 2))[0]
        if n is None and not c: break
        out += chr(c)
    return out


def text(t): a = alloc(2 * len(t) + 2); wput(a, t); return a


exe = open(os.path.join(PKG, "Web.exe"), "rb").read()
pe = struct.unpack_from("<I", exe, 0x3C)[0]; opt = pe + 24
entry, base, size = (struct.unpack_from("<I", exe, opt + i)[0] for i in (16, 28, 56))
uc.mem_map(base, size + 0xFFF & ~0xFFF)
for i in range(struct.unpack_from("<H", exe, pe + 6)[0]):
    vs, va, rs, ro = struct.unpack_from("<4I", exe, opt + struct.unpack_from("<H", exe, pe + 20)[0] + 40 * i + 8)
    uc.mem_write(base + va, exe[ro:ro + min(rs, vs)])
names, by_name = [], {}


def stub(name):
    if name not in by_name: by_name[name] = STUBS + 4 * len(names); uc.mem_write(by_name[name], b"\x70\x47\0\xbf"); names.append(name)
    return by_name[name] | 1


o = base + struct.unpack_from("<I", exe, opt + 104)[0]
while u32(o + 12):
    ilt, iat, k = base + (u32(o) or u32(o + 16)), base + u32(o + 16), 0
    while u32(ilt + 4 * k):
        n = cstr(base + u32(ilt + 4 * k) + 2)
        w32(iat + 4 * k, alloc(32) if n.startswith("?staticMetaObject") else stub(n)); k += 1
    o += 20

last, on_crash = [], []
now, did, links, timer, web, page, rules, looks, choice, quits, reply_error = 1000, [], {}, 0, 0, 0, [], "0\n\n", "0", 0, 0
opened, handler, threads, tried, errors, no_list, known, blocked, works, why = [], [], [], [], [], False, True, 0, True, "Connection to 1.2.3.4 refused by www.bbc.co.uk: https://bbc.co.uk/x no ssleay32.dll here."
FRAME, NET, REPLY, SETTINGS = 0x7000F100, 0x7000F200, 0x7000F300, 0x7000F400

# WebKit as text.c finds it: where its file says the addresses of what it calls are, what it has of the text library among them
WEBKIT, MODULES, TABLE = 9, {"Qt5WebKit.dll": 9}, 0x200
ICU = ["ubrk_" + x for x in "open openRules close setText setUText first next current following preceding isBoundary getRuleStatus".split()] + ["ucol_" + x for x in "open close strcoll getLocaleByType setAttribute getAttribute getStrength setStrength".split()] + \
      ["usearch_" + x for x in "open getCollator next getMatchedLength reset setText setPattern setOffset".split()]
READER = "??0QImageReader@@QAA@PAVQIODevice@@ABVQByteArray@@@Z"
KIT, CALLS = alloc(0x1000), ["u_foldCase_4_0", "utext_setup_4_0"] + [x + "_4_0" for x in ICU] + ["u_strlen_4_0", READER]
KIT_FILE = bytearray(4096); struct.pack_into("<I", KIT_FILE, 0x3C, 0x80); KIT_FILE[0x80:0x84] = b"PE\0\0"; struct.pack_into("<II", KIT_FILE, 0x80 + 24 + 96 + 96, TABLE, 4 * len(CALLS) + 4); KIT_FILE = bytes(KIT_FILE)
for i, x in enumerate(CALLS): w32(KIT + TABLE + 4 * i, stub(x))


def arg(i): return uc.reg_read(R[i]) if i < 4 else u32(uc.reg_read(UC_ARM_REG_SP) + 4 * (i - 4))


def on_call(_uc, at, _size, _):
    global timer, web, page, quits
    n, r = names[(at - STUBS) // 4], 0
    last.append(n)
    if n == "GetTickCount": r = now
    elif n == "LocalAlloc": r = alloc(arg(1))
    elif n == "CreateFileMappingW": assert (wstr(arg(5)), arg(4)) == ("LysviewWeb", PIXELS + 2 * 4 * 748 * 760); r = 4
    elif n == "MapViewOfFile": r = BLOCK
    elif n == "LoadLibraryW": r = MODULES.get(wstr(arg(0)), 8)
    elif n == "GetProcAddressW": r = stub(wstr(arg(1)))
    elif n == "GetModuleInformation": assert (arg(0), arg(1), arg(3)) == (0x42, WEBKIT, 12); w32(arg(2), KIT, 0x1000, 0); r = 1
    elif n == "TerminateProcess": did.append(("end", arg(0), arg(1))); uc.emu_stop()
    elif n == "GetModuleFileNameW" and arg(0) == WEBKIT: wput(arg(1), "\\SD2\\Qt5WebKit.dll"); r = 18
    elif n.startswith("?data@QBuffer"): r = arg(0) + 4
    elif n.startswith("?close@QBuffer"): w32(arg(0), 0)
    elif n.startswith("?setData@QBuffer"): assert not u32(arg(0)); w32(arg(0) + 4, array(bytes(uc.mem_read(arg(1), arg(2)))))
    elif n.startswith("?open@QBuffer"): assert arg(1) == 0x21; w32(arg(0), 1); r = 1
    elif n.startswith("??0QImageReader"): did.append(("reader", arg(1), arg(2))); r = arg(0)
    elif n == "utext_next32_4_0": r = 0xFFFFFFFF
    elif n == "GetModuleFileNameW": wput(arg(1), "\\HDD3\\app\\Web.exe"); r = 17
    elif n == "wsprintfW": t = wstr(arg(1)).replace("%s", wstr(arg(2))); wput(arg(0), t); r = len(t)
    # the firewall
    elif n == "FwpmEngineOpen0": rules.append(("open", arg(1), u32(arg(3) + 24))); w32(arg(4), 77)
    elif n == "FwpmSubLayerAdd0": rules.append(("sublayer", arg(0), u32(arg(1) + 40) & 0xFFFF))
    elif n == "FwpmFilterAdd0":
        f = arg(1); c = u32(f + 84)
        rules.append((u32(f + 24), u32(f + 72), bytes(uc.mem_read(u32(f + 76), 8)) == b"\xff" * 8, u32(f + 88), u32(f + 80), [(u32(c + 28 * i), u32(c + 28 * i + 16), u32(c + 28 * i + 20), u32(c + 28 * i + 24)) for i in range(2)]))
    # Qt
    elif n.startswith("?fromWCharArray@"): w32(arg(0), text(wstr(arg(1), arg(2)))); r = arg(0)
    elif n.startswith("?utf16@"): r = u32(arg(0))
    elif n.startswith("?toString@QVariant"): w32(arg(1), u32(arg(0))); r = arg(1)
    elif n.startswith("?fromUserInput@"): w32(arg(0), u32(arg(1))); r = arg(0)
    elif n.startswith("?host@QUrl"): assert arg(2) == 0; w32(arg(1), text(wstr(u32(arg(0))).split("//")[-1].split("/")[0])); r = arg(1)
    elif n == "??0QUrl@@QAA@XZ": w32(arg(0), text("")); r = arg(0)
    elif n.startswith("?requestedUrl@"): assert arg(0) == FRAME; w32(arg(1), text(looks_at)); r = arg(1)
    elif n.startswith("?connect@"): links[cstr(arg(2))[1:]] = (arg(1), arg(3), cstr(arg(4))[1:]); w32(arg(0), 1); r = arg(0)
    elif n.startswith("?startTimer"): timer, web, r = arg(1), arg(0), 1
    elif n.startswith("?exec@QApplication"): uc.emu_stop()
    elif n.startswith("?quit@"): quits += 1
    elif n.startswith("?supportsSsl"): r = 1
    elif n == "CreateFileW": r = 0xFFFFFFFF if no_list else 9; opened.append(wstr(arg(0)))
    elif n == "GetFileSize": r = 1000
    elif n == "ReadFile" and arg(2) == 4096: uc.mem_write(arg(1), KIT_FILE); w32(arg(3), 4096); r = 1
    elif n == "ReadFile": uc.mem_write(arg(1), b"list".ljust(1000, b".")); w32(arg(3), 1000); r = 1
    elif n.startswith("??0QByteArray"): w32(arg(0), arg(1)); assert arg(2) == 1000; r = arg(0)
    elif n.startswith("?fromData@QSslC"): assert cstr(u32(arg(1)))[:4] == "list" and arg(2) == 0; q = alloc(16); w32(q, 1, 0, 3, 124); w32(arg(0), q); r = arg(0)
    elif n.startswith("?addDefaultCa"): q = u32(arg(0)); did.append(("ca", u32(q + 12) - u32(q + 8)))
    elif n.startswith("?errorString@"): w32(arg(1), text(why)); r = arg(1)
    elif n == "AddVectoredExceptionHandler": on_crash.append(arg(1)); r = 1
    elif n.startswith("?qInstallMessageHandler"): handler.append(arg(0))
    # the check of the steps
    elif n == "CreateThread": threads.append(arg(2)); r = 11
    elif n == "gethostbyname":
        assert cstr(arg(0)) in ("bbc.co.uk", "www.wikipedia.org"); q = alloc(64); w32(q, 0, 0, 4 << 16 | 2, q + 16, q + 32, q + 36, 0, 0, 0x01020304, 0x05060708); r = q if known else 0
    elif n == "socket": r = 21
    elif n == "connect": tried.append((arg(0), bytes(uc.mem_read(arg(1), 8)), arg(2))); r = 0xFFFFFFFF if len(tried) <= blocked else 0
    elif n == "WSAGetLastError": r = 10013 if known else 11001
    elif n in ("SSL_CTX_new", "SSL_new", "SSLv23_client_method"): r = 31
    elif n == "SSL_ctrl": tried.append((arg(1), cstr(arg(3))))
    elif n == "SSL_connect": r = 1 if works else 0xFFFFFFFF
    elif n == "SSL_get_error": r = 1
    elif n == "ERR_get_error": r = errors.pop() if errors else 0
    elif n == "SSL_get_version": r = alloc(8); uc.mem_write(r, b"TLSv1.2\0")
    elif n.startswith("?error@QNetworkReply"): assert arg(0) == REPLY; r = reply_error
    elif n.startswith("??0QNetworkProxy"): assert [wstr(u32(arg(i))) for i in (2, 4, 5)] == [""] * 3; w32(arg(0), 0x9000 + arg(1)); r = arg(0)
    elif n.startswith("?setProxy@"): did.append(("proxy", arg(0) == NET, u32(arg(1))))
    elif n.startswith("?setNetworkAccessible"): did.append(("online", arg(0) == NET, arg(1)))
    # WebKit
    elif n.startswith("??0QWebPage"): page = r = arg(0)
    elif n.startswith("?mainFrame@"): r = FRAME
    elif n.startswith("?settings@"): r = SETTINGS
    elif n.startswith("?networkAccessManager@"): r = NET
    elif n.startswith("?setAttribute@"): did.append(("setting", arg(0) == SETTINGS, arg(1), arg(2)))
    elif n.startswith("?setViewportSize@"): did.append(("size", u32(arg(1)), u32(arg(1) + 4)))
    elif n.startswith("?load@QWebFrame"): did.append(("load", wstr(u32(arg(1)))))
    elif n.startswith("?setHtml@"): did.append(("html", wstr(u32(arg(1)))))
    elif n.startswith("?triggerAction@"): did.append(("action", arg(1), arg(2)))
    elif n.startswith("?evaluateJavaScript@"):
        s = wstr(u32(arg(2)))
        if s.startswith("(function(){var a="): a = looks
        elif "canPlayType" in s: a = 'video yes, mp4 "maybe"'
        elif "SELECT" in s: did.append(("choice", s[s.rindex("(") + 1:-1])); a = choice
        else: did.append(("script", s)); a = ""
        w32(arg(1), text(a)); r = arg(1)
    elif n.startswith("??0QImage"): did.append(("image", arg(1) - BLOCK - PIXELS, arg(2), arg(3), arg(4), arg(5))); r = arg(0)
    elif n.startswith("??0QRegion"): did.append(("region", arg(1), arg(2), arg(3), arg(4))); r = arg(0)
    elif n.startswith("?render@"): did.append(("render", arg(0) == FRAME))
    elif n.startswith("??0QMouseEvent"): did.append(("mouse", arg(1), struct.unpack("<2f", uc.mem_read(arg(2), 8)), arg(3), arg(4), arg(5))); r = arg(0)
    elif n.startswith("??0QKeyEvent"): did.append(("key", arg(1), arg(2), arg(3), wstr(u32(arg(4))), arg(5) & 0xFF, arg(6) & 0xFFFF)); r = arg(0)
    elif n.startswith("??0QFocusEvent"): did.append(("focus", arg(1), arg(2))); r = arg(0)
    elif n.startswith("?event@QWebPage"): did.append("event"); r = 1
    elif n.startswith("??0"): r = arg(0)
    uc.reg_write(R[0], int(r) & 0xFFFFFFFF)


uc.hook_add(UC_HOOK_CODE, on_call, begin=STUBS, end=STUBS + 0xEFFF)


def call(fn, *args):
    sp = STACK + 0x80000
    for r, v in zip(R, args): uc.reg_write(r, v & 0xFFFFFFFF)
    for i, v in enumerate(args[4:]): w32(sp + 4 * i, v)
    uc.reg_write(UC_ARM_REG_SP, sp); uc.reg_write(UC_ARM_REG_LR, BACK | 1)
    try: uc.emu_start(fn, BACK)
    except UcError as e: sys.exit("CRASH %s, pc %x lr %x, program at %x, last called %s" % (e, uc.reg_read(UC_ARM_REG_PC), uc.reg_read(UC_ARM_REG_LR), base, last[-6:]))
    return uc.reg_read(R[0])


SCRATCH, fails = alloc(256), []


def check(what, ok, seen=""):
    print(("ok    " if ok else "FAILED") + " " + what + ("" if ok else "   " + str(seen)))
    if not ok: fails.append(what)


def signal(name, *values):
    """finds the slot by name in the program's hand-written meta-object, as Qt does"""
    _from, to, slot = links[name]
    m = call(u32(u32(to)), to); strings, data = u32(m + 4), u32(m + 8)
    word = lambda i: bytes(uc.mem_read(strings + 16 * i + u32(strings + 16 * i + 12), u32(strings + 16 * i + 4))).decode()
    ids = {word(u32(data + 4 * (u32(data + 20) + 5 * i))) + "()": i for i in range(u32(data + 16))}
    w32(SCRATCH, 0, *[SCRATCH + 64 + 4 * i for i in range(len(values))]); w32(SCRATCH + 64, *values, 0)
    call(u32(m + 12), to, 0, ids[slot], SCRATCH)


def wait(ms, shown=True):
    """what happens meanwhile"""
    global now
    did.clear()
    for _ in range(ms // 15):
        now += 15; w32(BLOCK + 4, now)
        if shown: w32(BLOCK + SHOWN, u32(BLOCK + 2332))
        call(u32(u32(web) + 24), web, SCRATCH + 128)
    return [x for x in did if x != "event"]


def tell(*commands):
    for c in commands: p = u32(BLOCK + 276); w32(BLOCK + 284 + 8 * (p % 256), *c); w32(BLOCK + 276, p + 1)


def go(address): tell(*[(11, ord(c)) for c in address], (12, 0))
def answer(ok=1): w32(BLOCK + 16, ok); w32(BLOCK + 12, u32(BLOCK + 8))
state = lambda: struct.unpack("<i", uc.mem_read(BLOCK + STATE, 4))[0]
picture = lambda x: [y for y in x if y[0] in ("image", "region", "render")]
site = lambda: (u32(BLOCK + 8), cstr(BLOCK + 20))
log = lambda: [cstr(BLOCK + LINES + 300 * i) for i in range(u32(BLOCK + 3564))]

cmd = alloc(64); wput(cmd, "4711")
looks_at = ""
fresh = bytes(uc.mem_read(base, size))
check("without Lysview it ends at once", call(base + entry, 1, 0, cmd) == 1 and not links)
uc.mem_write(base, fresh); w32(BLOCK, 4711)
uc.reg_write(UC_ARM_REG_SP, STACK + 0xF0000)
for r, v in zip(R, (1, 0, cmd)): uc.reg_write(r, v)
uc.reg_write(UC_ARM_REG_LR, BACK | 1); uc.emu_start(base + entry, BACK)
check("it comes up", timer == 15 and state() == 3 and any("mp4" in x for x in log()), log())
slots = [u32(KIT + TABLE + 4 * i) for i in range(len(CALLS) + 1)]; inside = lambda a: base <= a < base + size
check("what WebKit asks the empty text library for is answered here, and nothing else", len(ICU) == 28 and [inside(a) for a in slots] == [False] * 2 + [True] * 28 + [False, True, False] and any("29 of 29" in x for x in log()), log())
P, PORT = 0x3971ef2b, 0xc35a604d
check("the firewall gets three hard permits in a session that goes with the program", rules == [("open", 10, 1), ("sublayer", 77, 0xFFFF)] + [(8, 4, True, 0x1002, 2, [(P, 0, 1, a), (PORT, 0, 2, b)]) for a, b in ((6, 443), (6, 80), (17, 53))], rules)
ours = {n: slots[2 + i] for i, n in enumerate(ICU)}; err = alloc(8); w32(err, 0)
words = call(ours["ubrk_open"], 1, 0, text("one two"), 7, err)
check("a text is split by it", words and [call(ours["ubrk_next"], words) for _ in range(4)] == [3, 4, 7, 0xFFFFFFFF] and call(ours["ubrk_isBoundary"], words, 4) & 255 == 1 and call(ours["ubrk_isBoundary"], words, 5) & 255 == 0)
call(ours["ubrk_close"], words); check("sorted", call(ours["ucol_strcoll"], 1, text("Abc"), 3, text("abd"), 3) == 0xFFFFFFFF and call(ours["usearch_next"], 1, err) == 0xFFFFFFFF)
check("the certificates, the network, the storage, the size", ("ca", 121) in did and opened == ["\\SD2\\Qt5WebKit.dll", "\\HDD3\\app\\ca.pem"] and any("certificates 121" in x for x in log()) and ("online", True, 1) in did and ("proxy", True, 0x9002) in did and ("setting", True, 13, 1) in did and ("size", 748, 656) in did, did)
check("the signals are taken from the right objects", {k: v[0] for k, v in links.items()} == {**{s: page for s in ("loadStarted()", "loadProgress(int)", "loadFinished(bool)", "repaintRequested(QRect)", "scrollRequested(int,int,QRect)")}, "finished(QNetworkReply*)": NET}, links)

# the page's virtual functions: Qt 5.1.0's qwebpage.h gives their order, after the eleven of QObject
order = ["triggerAction", "extension", None, "stop", "window", "createPlugin", "acceptNavigationRequest", "file", None, "yes", "no", None, "userAgentForUrl"]
seen, table = [], u32(page)
for i, what in enumerate(order):
    n = len(last)
    r = call(u32(table + 4 * (11 + i)), page, SCRATCH + 32, SCRATCH + 40, SCRATCH + 48, SCRATCH + 56)
    hit = last[n:]
    if what in ("triggerAction", "extension", "createPlugin", "acceptNavigationRequest", "userAgentForUrl"): seen.append(bool(hit) and hit[0].startswith("?" + what))
    elif what == "window": seen.append(r == page)
    elif what == "file": seen.append(hit == ["?fromWCharArray@QString@@SA?AV1@PBGH@Z"] and r == SCRATCH + 32)
    elif what in ("yes", "stop"): seen.append(r & 0xFF == 1)
    elif what == "no": seen.append(r & 0xFF == 0)
    else: seen.append(not hit)
check("no page can open a window or a question: each is answered in its place", all(seen), list(zip(order, seen)))

w = wait(30); check("the page is drawn into the shared memory, whole", picture(w) == [("image", 4 * 748 * 760, 748, 656, 2992, 4), ("region", 0, 0, 748, 656), ("render", True)], w)
check("and not again when nothing has changed", not picture(wait(300)))
signal("repaintRequested(QRect)"); w = wait(15); check("a change is drawn into the other half", picture(w)[0][1] == 0, w)
signal("repaintRequested(QRect)"); check("a picture that nobody has taken yet is not overwritten", not picture(wait(300, shown=False))); check("but goes on once it is taken", picture(wait(30)))

call(threads[0], 0); check("whether a site is reached that the unit was not told of", len(threads) == 1 and "check of a site the unit was not told of" in "".join(log()) and tried[-1] == (55, "www.wikipedia.org") and "encryption works" in log()[-1], (tried, log()[-3:]))

go("https://bbc.co.uk/news"); w = wait(60)
check("an address: the site is asked for first", site() == (1, "bbc.co.uk") and state() == 2 and not [x for x in w if x[0] == "load"], (site(), w))
answer(); w = wait(30); check("then opened", ("load", "https://bbc.co.uk/news") in w, w)
looks_at = "https://bbc.co.uk/news"; signal("loadStarted()"); signal("loadProgress(int)", 40); check("how far it is", state() == 2 and u32(BLOCK + STATE + 4) == 40 and site()[0] == 1)
signal("loadFinished(bool)", 0); w = wait(30); check("the first failure is tried once more", w.count(("load", looks_at)) == 1 and state() == 2, w)
signal("loadStarted()"); signal("loadFinished(bool)", 0); w = wait(500); check("the second is said", state() == -1 and not [x for x in w if x[0] == "load"], (state(), w))


def steps(**how):
    """what the check of the steps, begun by the failure above, says"""
    globals().update(how); tried.clear(); n = len(log()); call(threads[-1], 0)
    return "\n".join(log()[n:])


check("a failure begins the check of the steps, once", len(threads) == 2)
s = steps(blocked=9); check("an address that the unit blocks", tried == [(21, struct.pack("<HHI", 2, 0xBB01, a), 16) for a in (0x01020304, 0x05060708)] and s.count("FAILS, error 10013") == 2, (s, tried))
s = steps(blocked=1); check("the second address is taken, and the encryption begun with the site's name", "address 2 is reached" in s and "encryption works, TLSv1.2" in s and tried[-1] == (55, "bbc.co.uk"), (s, tried))
s = steps(blocked=0, works=False, errors=[0x1407742E]); check("an encryption that fails", "encryption FAILS" in s, s)
s = steps(known=False); check("a name that is not found", "0 addresses, error 11001" in s, s); known = True
tell((17, 2)); w = wait(30); check("and its button opens it again", ("load", looks_at) in w, w)
signal("loadStarted()"); looks = "1\nhttps://bbc.co.uk/news\nHome \u2013 BBC"; signal("loadFinished(bool)", 1); wait(30)
check("loaded: address, name, and that it waits for text", state() == 3 and wstr(BLOCK + URL) == looks_at and wstr(BLOCK + TITLE) == "Home \u2013 BBC" and u32(BLOCK + STATE + 8) == 1 and u32(BLOCK + TEXT) == 1, wstr(BLOCK + TITLE))
go("https://bbc.co.uk/sport"); w = wait(30); check("the same site is not asked for twice", site()[0] == 1 and ("load", "https://bbc.co.uk/sport") in w, w)
looks_at = "https://example.org/a"; signal("loadStarted()"); check("a link to another site is asked for on the way", site() == (2, "example.org")); signal("loadFinished(bool)", 0)
check("its failure waits for the answer", not [x for x in wait(300) if x[0] == "load"]); answer(0); check("whatever that is", ("load", looks_at) in wait(30)); signal("loadFinished(bool)", 1)
go("https://slow.org"); check("no answer at all", not [x for x in wait(4500) if x[0] == "load"]); check("does not hold it for ever", ("load", "https://slow.org") in wait(1000))
signal("loadStarted()"); tell((17, 3)); w = wait(30); signal("loadFinished(bool)", 0); w += wait(500); check("stopped by hand is no failure", ("action", 10, 0) in w and state() == 3 and not [x for x in w if x[0] == "load"], (w, state()))

at = lambda x, y: x << 16 | y
tell((13, at(300, 200)), (15, at(300, 200))); w = wait(15)
check("a tap is a click there", ("choice", "300,200") in w and [x for x in w if x[0] == "mouse"] == [("mouse", 5, (300, 200), 0, 0, 0), ("mouse", 2, (300, 200), 1, 1, 0), ("mouse", 3, (300, 200), 1, 0, 0)] and did.count("event") == 3, w)
choice = "1"; tell((13, at(3, 2)), (15, at(3, 2))); check("a list box takes it for itself", not [x for x in wait(15) if x[0] == "mouse"]); choice = "0"
tell((13, at(300, 400)), (14, at(300, 390)), (14, at(302, 300)), (14, at(300, 250)), (15, at(300, 250))); w = wait(15)
check("a swipe moves the page by as much and clicks nothing", [x[1][-15:] for x in w if x[0] == "script"] == ["(300,400,0,150)"] and not [x for x in w if x[0] == "mouse"], w)
tell((16, ord("a")), (16, ord("B")), (16, 8), (16, 13)); w = [x for x in wait(15) if x[0] == "key"]
check("keys", w == [("key", up, c, 0, t, 0, 1) for c, t in ((65, "a"), (66, "B"), (0x01000003, "\b"), (0x01000004, "\r")) for up in (6, 7)], w)
tell((17, 0), (17, 1), (17, 6), (17, 5)); w = wait(15); check("back, forward, pause, down", ("action", 8, 0) in w and ("action", 9, 0) in w and any(x[0] == "script" and "pause()" in x[1] for x in w) and any(x[0] == "script" and x[1].endswith(",0,492)") for x in w), w)
tell((18, 380)); w = wait(30); check("less room for the keyboard: the field stays in sight", ("size", 748, 380) in w and any(x[0] == "script" and "scrollIntoView" in x[1] for x in w) and picture(w)[0][3] == 380, w)
tell((18, 5000), (18, 0), (99, 1)); check("nonsense changes nothing", not [x for x in wait(15) if x[0] == "size"])
reply_error = 99; signal("finished(QNetworkReply*)", REPLY); w32(SCRATCH, text(why)); call(handler[0], 1, 0, SCRATCH); check("the reason is in the log without what may be an address", sum("Connection to (-) refused by (-) (-) no ssleay32.dll here." in x for x in log()) == 2, log())
check("a refused connection is in the log, and no address is", any("error 99" in x for x in log()) and not any(s in x for x in log() for s in ("bbc", "example", "slow.org")), log())

w32(BLOCK, 4712); w = wait(15); check("another browser is wanted: the page is emptied, so that its video lets go", ("html", "") in w and not quits, w)
s = state(); signal("loadFinished(bool)", 0); check("and the memory is left to the other", state() == s); wait(450); check("then it ends", quits > 0)

# an error inside WebKit: record, registers (flags, r0-r15), the stack below the page's
sp = STACK + 0xE0000; w32(sp, 1, 0x4AB12345, 7, 0x4BD11111)
def crash(pc, code=0xC0000005):
    info, rec, regs = alloc(8), alloc(64), alloc(80); w32(info, rec, regs); w32(rec, code, 0, 0, pc, 2, 0, 0x78); w32(regs + 56, sp, 0x4BDC2400, pc); did.clear(); w32(BLOCK + 3568, u32(BLOCK + 3564)); call(on_crash[0], info); return list(did)
check("the unit trying an address, or naming a thread, ends nothing", not crash(0x400224B8) and not crash(0x4BDAC664, 0x406D1388))
check("an error in WebKit ends the program, so that the page can say so", crash(0x4BDAC664) == [("end", 0x42, 0xC0000005)], did)
check("and the log has the way there", any("stack: 4ab12345 4bd11111" in x for x in log()), log()[-3:])

def array(d): q = alloc(16 + len(d)); w32(q, 1, len(d), len(d), 16); uc.mem_write(q + 16, d); return q
def pictures(data):
    """what Qt is given for it"""
    q = alloc(8); w32(q, 1, array(data)); did.clear(); assert call(slots[31], 0x1234, q, 0x5678) == 0x1234 and did == [("reader", q, 0x5678)] and u32(q) == 1
    a = u32(q + 4); return bytes(uc.mem_read(a + 16, u32(a + 4)))
def close(a, b): return a.size == b.size and max(x for lo, x in ImageChops.difference(a, b).getextrema()) <= 24
photo = Image.merge("RGB", [Image.linear_gradient("L").resize((97, 61)), Image.radial_gradient("L").resize((97, 61)), Image.linear_gradient("L").rotate(90).resize((97, 61))])
def jpeg(p, **how): f = io.BytesIO(); p.save(f, "JPEG", quality=92, **how); return f.getvalue()
for what, d in (("a photo", jpeg(photo)), ("one that comes in passes", jpeg(photo, progressive=True)), ("one with full colours", jpeg(photo, subsampling=0)), ("a grey one", jpeg(photo.convert("L")))):
    got, want = Image.open(io.BytesIO(pictures(d))), Image.open(io.BytesIO(d)).convert("RGB"); check(what + " becomes a bitmap", got.format == "BMP" and close(got.convert("RGB"), want), got)
png = io.BytesIO(); photo.save(png, "PNG"); whole = jpeg(photo); huge = jpeg(Image.new("L", (3000, 2000)))
check("others, broken and very large ones stay as they are", all(pictures(d) == d for d in (png.getvalue(), whole[:40], b"\xff\xd8\xff" + b"x" * 200, huge, b"", b"RIFF1234WEBPVP8 ")))
random.seed(1)
for i in range(150): d = bytearray(whole); [d.__setitem__(random.randrange(2, len(d)), random.randrange(256)) for _ in range(6)]; pictures(bytes(d[:random.randrange(60, len(d))]))
check("damaged ones end nothing", True)

with tempfile.TemporaryDirectory() as t:               # text.c's rules, on this computer
    here = os.path.dirname(os.path.abspath(__file__)); r = subprocess.run("gcc -g -fsanitize=address,undefined -fshort-wchar -w -DTEXT_TEST -Iweb -o %s/x web/text.c && %s/x" % (t, t), shell=True, cwd=here, capture_output=True, text=True)
    check("where texts may be split", r.returncode == 0, r.stdout + r.stderr)
print("%d failed" % len(fails)); sys.exit(1 if fails else 0)
