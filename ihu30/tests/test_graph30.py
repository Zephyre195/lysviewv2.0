#!/usr/bin/env python3
"""view/graph30.c, the picture of an IHU 3.0, built for the PC and run against stand-ins for the unit's filters and display: graph30_test.c.

  python ihu30/tests/test_graph30.py                        needs: pip install ziglang

It keeps addresses in 32 bits, so it is built for 32-bit programs. As Thumb code it is closest to what the unit runs, and goes through the ARM steps (DOOR):
that needs qemu-arm on a PC with Linux (qemu-user, which has the unit's Cortex-A9), or on a Mac Docker and the image that tests/test_arm.py makes. As x86 code it runs on Windows and Linux as it is."""
import os
import platform
import shutil
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor

HERE = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
T, OUT = os.path.join(HERE, "tests"), os.path.join(os.path.dirname(HERE), "build", "ihu30", "host")
SOURCE = os.path.join(T, "graph30_test.c")
MOST_SECONDS = 60
PARTS = [], ["at-60"]
FLAGS = ["-O1", "-w", "-I" + os.path.join(T, "host30")]
CC = [sys.executable, "-m", "ziglang", "cc"]
LINUX = {"x86": "x86-linux-musl", "thumb": "thumb-linux-musleabihf"}


def build(name, target, *more):
    """the program, or what the compiler says against it"""
    exe = os.path.join(OUT, "graph30_test-" + name)
    made = subprocess.run(CC + ["-target", target, *more] + FLAGS + [SOURCE, "-o", exe], capture_output=True, text=True)
    return exe, made.stderr if made.returncode else ""


def run(command, stop=lambda: None):
    done = [run_part(command + part, stop) for part in PARTS]
    return int(any(bad for bad, _ in done)), "\n".join(text for _, text in done)


def run_part(command, stop):
    ran = subprocess.Popen(command, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
    try:
        text = ran.communicate(timeout=MOST_SECONDS)[0]
        return ran.returncode, text
    except subprocess.TimeoutExpired:
        stop(); ran.kill()
        return 1, ran.communicate()[0] + "\nstopped: not done after %d s" % MOST_SECONDS


QEMU = ["qemu-arm", "-cpu", "cortex-a9"]


def on_linux(name, in_container):
    exe, wrong = build(name, LINUX[name], "-static", "-I" + os.path.join(T, "host30", "posix"))
    if wrong: return 1, wrong
    if not in_container: return run(QEMU * (name == "thumb") + [exe])
    container = "lysview-graph30-%s-%d" % (name, os.getpid())
    return run(["docker", "run", "--rm", "--name", container, "--network", "none", "-v", OUT + ":/out", "lysview-qemu"] + QEMU * (name == "thumb") + ["/out/" + os.path.basename(exe)], lambda: subprocess.run(["docker", "kill", container], capture_output=True))


def on_windows(name, _):
    exe, wrong = build(name + ".exe", "x86-windows-gnu")
    return (1, wrong) if wrong else run([exe])


def docker(): return shutil.which("docker") and not subprocess.run(["docker", "version"], capture_output=True).returncode


os.makedirs(OUT, exist_ok=True)
if os.name == "nt": how, names, in_container = on_windows, ["x86"], False
elif sys.platform == "linux" and platform.machine() == "x86_64": how, names, in_container = on_linux, list(LINUX) if shutil.which(QEMU[0]) else ["x86"], False
elif docker(): how, names, in_container = on_linux, list(LINUX) if platform.machine() == "x86_64" else ["thumb"], True
else: sys.exit("FAILED: this needs a PC with Windows or Linux, or Docker")
with ThreadPoolExecutor() as pool: done = list(pool.map(lambda n: how(n, in_container), names))
if "thumb" not in names: print("not run as Thumb code, which is what the unit runs: that needs qemu-arm (qemu-user) or Docker")
for name, (bad, text) in zip(names, done): print("==== %s: %s\n%s" % (name, "FAILED (%d)" % bad if bad else "ok", text))
sys.exit(any(bad for bad, _ in done))
