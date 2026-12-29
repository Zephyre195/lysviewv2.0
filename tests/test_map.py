#!/usr/bin/env python3
"""Tests of the iPhone's map behind the wheel: view/display.c, map.c, inside.c and what carplay.c remembers of it.

  python tests/test_map.py           needs: pip install ziglang, and Node.js

The files themselves are compiled, for 32-bit WebAssembly, against a made-up display chip and a made-up DiPO.exe that note every write. So this shows
that nothing is written where it should not be and that all is put back, not that a car behaves like them. inside.c's ARM code is left out."""
import os
import shutil
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
sys.path.insert(0, os.path.join(ROOT, "ihu"))
import toolchain  # noqa: E402
OUT = os.path.join(ROOT, "build", "tests")
FLAGS = ("-U__SIZE_TYPE__ -D__SIZE_TYPE__=unsigned -target wasm32-freestanding -std=gnu11 -O1 -fshort-wchar -fno-builtin -fsanitize=undefined -fsanitize-trap=undefined -fno-sanitize=function,alignment -nostdlib -Wall -Wextra "
         "-Wno-ignored-attributes -Wno-unknown-attributes -Wno-unused-function -Wno-missing-field-initializers -Wno-builtin-macro-redefined -Wno-incompatible-library-redeclaration -Wno-int-to-void-pointer-cast "
         "-Wl,--no-entry -Wl,--import-symbols -Wl,--export-table -Wl,--growable-table -Wl,--initial-memory=268435456 -Wl,-z,stack-size=1048576").split()


def build(name):
    exe = os.path.join(OUT, name + ".wasm")
    subprocess.run([sys.executable, "-m", "ziglang", "cc", *FLAGS, *["-I" + os.path.join(ROOT, p) for p in ("build/tests", "view", "ihu/openihu/include", "ihu/libc")],
                    os.path.join(HERE, name + ".c"), os.path.join(ROOT, "view", "util.c"), os.path.join(ROOT, "view", "h264.c"), "-o", exe], check=True)
    return exe


if __name__ == "__main__":
    if not shutil.which("node"): sys.exit("needs Node.js")
    os.makedirs(OUT, exist_ok=True)
    funcs = toolchain.parse_spec([os.path.join(ROOT, "ihu", "openihu", "spec", "coredll.spec"), os.path.join(ROOT, "view", "coredll_more.spec")])
    with open(os.path.join(OUT, "imports_coredll.h"), "w") as f: f.write("".join("%s %s(%s);\n" % (ret, fn, ", ".join(args) or "void") for _, ret, fn, args in funcs))
    names = sys.argv[1:] or ["display_test", "map_test", "inside_test", "marks_test"]
    with ThreadPoolExecutor() as pool: files = list(pool.map(build, names))
    with ThreadPoolExecutor() as pool: done = list(pool.map(lambda f: subprocess.run(["node", os.path.join(HERE, "run.mjs"), f], text=True, stdout=subprocess.PIPE, stderr=subprocess.STDOUT), files))
    print("".join(d.stdout for d in done), end="")
    sys.exit(any(d.returncode for d in done))
