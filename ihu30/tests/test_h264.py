"""The decoder for a 3.0 (ihu30/h264, auto/third_party/ffmpeg) on this PC with real threads: what several workers make must be what one makes, to the last bit,
and the thread sanitizer must have nothing to say. python ihu30/tests/test_h264.py [other.h264 ...]"""
import os, re, shutil, subprocess, sys, tempfile
from concurrent.futures import ThreadPoolExecutor
HERE = os.path.dirname(os.path.abspath(__file__)); ROOT = os.path.dirname(os.path.dirname(HERE)); sys.path.insert(0, ROOT)
import build
out = tempfile.mkdtemp()
sources = [s for s in build.SOURCES30 if s.endswith(".c") and "/arm/" not in s] + [os.path.join(HERE, "h264_main.c")]
flags = "-w -g -O2 -std=gnu11 -fno-math-errno -DHAVE_AV_CONFIG_H".split() + ["-I" + d for d in (os.path.join(out, "inc"), build.PORT30, build.FF)]
os.makedirs(os.path.join(out, "inc")); shutil.copy(os.path.join(build.PORT30, "libc", "math.h"), os.path.join(out, "inc"))      # config.h says there are no functions like round()


def make(name, more):
    os.makedirs(os.path.join(out, name)); objs = build.compile_all(["cc"] + more, flags, sources, os.path.join(out, name))
    exe = os.path.join(out, name + ".exe"); subprocess.run(["cc", *more, "-o", exe, *objs], check=True); return exe


plain, checked = make("plain", ["-fsanitize=address,undefined", "-fno-sanitize=alignment,shift,signed-integer-overflow"]), make("tsan", ["-fsanitize=thread"])
clips = [os.path.join(HERE, "data", "phone.h264")] + sys.argv[1:]
COUNTS = range(2, 1 + int(re.search(r"define H264_WORKERS (\d)", open(os.path.join(build.PORT30, "h264.h")).read())[1]))      # the workers there can be


NO_FAKE_STACK = dict(os.environ, ASAN_OPTIONS="detect_stack_use_after_return=0")      # h264.c finds the worker it is on by the stack's address


def run(exe, clip, workers, how, n):
    r = subprocess.run([exe, clip, str(workers), how, str(n)], capture_output=True, text=True, timeout=300, env=NO_FAKE_STACK)
    return r.returncode, r.stdout, r.stderr


def lines(said):
    """what is shown: nothing from a broken picture on until the next key picture (view/video.c). What is built on a broken one is not the same each time"""
    keep, on = [], False
    for l in said.splitlines():
        if "broken" in l or "turn" in l: on = False
        elif " key " in l: on = True
        if on and "whole" in l or not re.match(r"\d", l) and "memory" not in l or "broken" in l and " key " in l: keep.append(l)
    return keep


def one(job):
    clip, (how, n), exe, times, w = job
    want, name = run(plain, clip, 1, how if how not in ("stop", "late") else "none", n), "%s, %s, %s %d, %d workers" % (os.path.basename(clip), os.path.basename(exe), how, n, w)
    good = not want[0] and "dead" not in want[1] and ("broken" in want[1]) == (how == "cut" or how == "gone")
    for _ in range(times):
        got = run(exe, clip, w, how, n)
        if how == "stop": right = "dead" in got[1].split("turn 1")[0] and lines(got[1].split("turn 1")[1]) == lines(want[1].split("turn 1")[1])      # opened again, it is as good as new
        elif how == "late": right = "held: closed 0, opened 0, at once\n" in got[1] and lines(got[1].partition("turn 1")[2]) == lines(want[1].split("turn 1")[1])
        else: right = lines(got[1]) == lines(want[1])
        if got[0] or got[2] or not right: good = False; print(name, got[0], got[2][:3000], [x for x in zip(lines(want[1]), lines(got[1])) if x[0] != x[1]][:3])
    print("ok    " if good else "FAILED", name, "%d pictures," % (sum("whole" in l for l in lines(want[1])) // 2), want[1].splitlines()[-1], "with one,", got[1].splitlines()[-1], "with %d" % w)
    return good


with ThreadPoolExecutor(6) as pool:
    results = list(pool.map(one, [(clips[0], ("late", 6), e, 1, w) for w in COUNTS for e in (plain, checked)] + [(c, h, e, 2, w) for w in COUNTS for c in clips for h in (("none", 0), ("cut", 0), ("cut", 5), ("gone", 7), ("alone", 9), ("stop", 3), ("stop", 11), ("time", 0)) for e in (plain, checked)] + [(os.path.join(HERE, "data", "fine.h264"), ("none", 0), plain, 1, w) for w in COUNTS]))      # fine: 1122 x 1284
for exe in (plain, checked):                          # FFmpeg's pools of tables, which the workers share: is there a lock? (config.h, HAVE_PTHREADS)
    r = subprocess.run([exe, "pool"], capture_output=True, text=True, timeout=300); good = not r.returncode and not r.stderr; results.append(good)
    print("ok    " if good else "FAILED", "%s, four threads at one pool: %s" % (os.path.basename(exe), r.stdout.strip() or r.returncode), r.stderr[:600])
sys.exit(not all(results))
