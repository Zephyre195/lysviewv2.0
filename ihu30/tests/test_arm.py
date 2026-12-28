#!/usr/bin/env python3
"""The decoder as it is in Lysview.exe, for the unit's processor with NEON, run on a PC in an emulator of a Cortex-A9. The code is Thumb-2,
as in the car: A32 would give other numbers.

  python ihu30/tests/test_arm.py [more videos.h264]        needs Docker, ziglang and a C compiler; the first time some minutes to build the emulator

It checks that the pictures are to the last bit those of the plain C decoder on this PC, and says how much work a picture is, and where.
An emulator knows no clock: the milliseconds are an estimate from what is counted (instructions, branches, and what misses the simulated
caches). In a car 20 ms and 1 ms for each kB were measured, which it came near to. It is there to compare two builds.

The cost of opening the decoder is kept apart from a picture's cost, by comparing one pass with two passes in one opening. The program
opens the decoder twice (two turns), so the clip once costs A = 2 O + 2 p (O one opening, p one pass), and the clip written twice in a row,
as one file, costs B = 2 O + 4 p. So one pass p = (B - A) / 2 and one opening O = A / 2 - p, per function. A picture's cost is p divided by
the pictures in one pass. The harness's own copies of the pictures (calloc) are left out.
"""
import os
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.dirname(os.path.dirname(HERE)))
import build  # noqa: E402

OUT, IMAGE = os.path.join(build.OUT, "test", "arm"), "lysview-qemu"
os.makedirs(os.path.join(OUT, "inc"), exist_ok=True)
open(os.path.join(OUT, "inc", "math.h"), "w").write(open(os.path.join(build.PORT30, "libc", "math.h")).read())
INC = ["-I" + d for d in (os.path.join(OUT, "inc"), build.PORT30, build.FF)]
COMMON = "-w -g -O2 -std=gnu11 -fno-math-errno -DHAVE_AV_CONFIG_H".split() + INC
ARM_CC = [sys.executable, "-m", "ziglang", "cc", "-target", "thumb-linux-musleabihf", "-mcpu=cortex_a9"]
ARM = "-mthumb -mno-unaligned-access -fno-vectorize -fno-slp-vectorize -fno-stack-protector -ffunction-sections -fdata-sections -mfpu=neon -fno-sanitize=undefined".split()
MAIN, FILTERS, MEM = os.path.join(HERE, "h264_main.c"), os.path.join(HERE, "arm", "filters.c"), os.path.join(HERE, "arm", "memory.c")


def program(name, cc, flags, sources, link=(), more=()):
    """sources with COMMON + flags; more: (flags, sources) pairs that are compiled too (the test's own main, without the unit's headers)"""
    d = os.path.join(OUT, name + ".o")
    os.makedirs(d, exist_ok=True)
    objs = build.compile_all(cc, COMMON + flags, sources, d)
    for f, more_sources in more: objs += build.compile_all(cc, COMMON + f, more_sources, d)
    subprocess.check_call(cc + list(link) + ["-o", os.path.join(OUT, name)] + objs)


def docker(command, *folders):
    mounts = [x for host, there in folders + ((OUT, "/out"),) for x in ("-v", "%s:%s" % (host, there))]
    return subprocess.run(["docker", "run", "--rm", "--network", "none", *mounts, IMAGE, "bash", "-c", command], text=True, capture_output=True)


def pictures(text): return [x for x in text.splitlines() if x.split()[2:3] in (["whole"], ["broken"])]


def cost(video):
    """per function, over the whole program run (both openings): instructions, NEON, branches, memory, misses to L1 and to L2"""
    folder, name = os.path.split(video)
    r = docker("COST=/tmp/cost qemu-arm -cpu cortex-a9 -plugin /out/cost.so /out/arm /v/%s 1 time 0 >/dev/null && cat /tmp/cost" % name, (folder, "/v"))
    assert not r.returncode, r.stderr
    return {p[0]: tuple(map(int, p[1:])) for p in map(str.split, r.stdout.splitlines()) if p[0] not in ("calloc", "main", "h264_out", "h264_got")}


def score(row):
    """what a count is worth in cycles: an instruction, a NEON one, a branch 3 more, a miss to L1 25 more, a miss to L2 120 more"""
    insn, neon, branch, _, miss1, miss2 = row
    return insn + neon + 3 * branch + 25 * miss1 + 120 * miss2


ZERO = (0,) * 6


def twice(video, k):
    """the clip written two times in a row, as one file: a second pass in each opening"""
    path = os.path.join(OUT, "twice%d_%s" % (k, os.path.basename(video)))
    open(path, "wb").write(open(video, "rb").read() * 2)
    return path


def passes(once, doubled):
    """per function: (one pass, one opening), from A = once and B = doubled as above"""
    out = {}
    for k in set(once) | set(doubled):
        a, b = once.get(k, ZERO), doubled.get(k, ZERO)
        p = tuple((y - x) / 2 for x, y in zip(a, b))
        out[k] = (p, tuple(x / 2 - q for x, q in zip(a, p)))
    return out


WATCH = ("decode_cabac_residual_nondc_internal", "ihu_cabac_sig4", "ihu_cabac_sig8", "decode_cabac_residual_dc_internal", "ff_h264_decode_mb_cabac")
BINS, CABAC = os.path.join(HERE, "arm", "bins.c"), os.path.join(build.FF, "libavcodec", "cabac.c")


def check(what, ok, seen=""):
    print(("ok     " if ok else "FAILED ") + what + ("" if ok else "   " + str(seen)))
    return ok


if subprocess.run(["docker", "image", "inspect", IMAGE], capture_output=True).returncode:
    subprocess.check_call(["docker", "build", "-t", IMAGE, os.path.join(HERE, "arm")])
only_c = os.path.join(OUT, "only_c.c")
open(only_c, "w").write('#define ONLY_C\n#include "%s"\n' % FILTERS)
some = [s for s in build.SOURCES30 if any(k in s for k in ("h264dsp", "h264idct", "deblock", "startcode", "mathtables"))]
with ThreadPoolExecutor() as pool:
    jobs = [pool.submit(program, "pc", ["cc"], [], [s for s in build.SOURCES30 if s.endswith(".c") and "/arm/" not in s] + [MAIN]),
            pool.submit(program, "arm", ARM_CC, ARM + build.FLAGS30, build.SOURCES30, ["-static"], [(ARM, [MAIN])]), pool.submit(program, "filters", ARM_CC, ARM, some + [FILTERS, only_c], ["-static"]),
            pool.submit(program, "mem", ARM_CC, ARM, [MEM, os.path.join(build.PORT30, "mem.S")], ["-static"]),
            pool.submit(program, "bins_pc", ["cc"], [], [BINS, CABAC]),
            pool.submit(program, "bins", ARM_CC, ARM, [BINS, CABAC, os.path.join(build.PORT30, "cabac_arm.S")], ["-static"])]
    for j in jobs: j.result()
    made = docker("gcc -O2 -shared -fPIC -o /out/cost.so /t/cost.c -I/usr/local/include $(pkg-config --cflags --libs glib-2.0)", (os.path.join(HERE, "arm"), "/t"))
    assert not made.returncode, made.stderr
    videos = [os.path.join(HERE, "data", n) for n in ("phone.h264", "fine.h264")] + [os.path.abspath(v) for v in sys.argv[1:]]
    filters = pool.submit(docker, "qemu-arm -cpu cortex-a9 /out/filters")
    bins = pool.submit(docker, "qemu-arm -cpu cortex-a9 /out/bins")
    memory = pool.submit(docker, "qemu-arm -cpu cortex-a9 /out/mem")
    bins_pc = subprocess.run([os.path.join(OUT, "bins_pc")], text=True, capture_output=True)
    here = [pool.submit(subprocess.run, [os.path.join(OUT, "pc"), v, "1", "none", "0"], text=True, capture_output=True) for v in videos]
    there = [pool.submit(docker, "qemu-arm -cpu cortex-a9 /out/arm /v/%s 2 none 0" % os.path.basename(v), (os.path.dirname(v), "/v")) for v in videos]
    phone = videos[0]
    cut = {at: (pool.submit(subprocess.run, [os.path.join(OUT, "pc"), phone, "1", "cut", str(at)], text=True, capture_output=True),
                pool.submit(docker, "qemu-arm -cpu cortex-a9 /out/arm /v/%s 1 cut %d" % (os.path.basename(phone), at), (os.path.dirname(phone), "/v"))) for at in (0, 5, 12)}
    twins = [twice(v, k) for k, v in enumerate(videos)]
    once = [pool.submit(cost, v) for v in videos]
    doubled = [pool.submit(cost, t) for t in twins]
    good = check("the filters with NEON do what those in C do: " + filters.result().stdout.strip(), not filters.result().returncode, filters.result())
    good = check("memcpy, memset and memmove (ihu30/h264/mem.S) do what the byte loops do: " + memory.result().stdout.strip(), not memory.result().returncode, memory.result().stdout + memory.result().stderr) and good
    for at in (0, 5, 12):
        a, b = cut[at][0].result().stdout.split("\n"), cut[at][1].result().stdout.split("\n")
        said = lambda out: [l.split()[:3] for l in out if "whole" in l or "broken" in l]      # not what is in them: nothing after a broken one is shown
        good = check("picture %d is cut: it and what is built on it is broken, as on this PC" % at, said(a) and said(a) == said(b) and said(b)[at][2] == "broken", (said(a), said(b))) and good
    bins = bins.result()
    good = check("the CABAC steps (bins, signs, bypass, significance) give FFmpeg's checked C on streams that run out, and never read past the padding: " + bins_pc.stdout.strip(),
                 not bins_pc.returncode and not bins.returncode and bins_pc.stdout == bins.stdout, (bins_pc.stdout, bins.stdout, bins.stderr[-300:])) and good
    for v, a, b, c, d in zip(videos, here, there, once, doubled):
        a, b = pictures(a.result().stdout), pictures(b.result().stdout)
        n = len(a) // 2                                   # the program opens the decoder twice, and each opening gives all of them
        good = check("%s: %d pictures are whole, and the same as on this PC" % (os.path.basename(v), n), a and a == b and not any("broken" in x for x in a), (len(a), len(b), a[:3])) and good
        p = passes(c.result(), d.result())
        ms = lambda row: score(row) / n / 1e6               # ms a picture on one processor of 1 GHz
        total = sum(score(q) for q, _ in p.values())
        print("       about %.2f ms a picture (%.1f kB), not counting the opening" % (
            total / n / 1e6, os.path.getsize(v) / n / 1024))
        for k in WATCH:
            q = p.get(k, (ZERO, None))[0]
            print("       %-36s %8.1f thousand instructions a picture, %6.3f ms a picture" % (k, q[0] / n / 1e3, ms(q)))
        for k, (q, _) in sorted(p.items(), key=lambda kv: -score(kv[1][0]))[:8]:
            print("       %5.1f%%  %-36s %7.0f thousand instructions, %5.1f thousand times to memory" % (100 * score(q) / total, k, q[0] / n / 1e3, q[5] / n / 1e3))
sys.exit(0 if good else "FAILED")
