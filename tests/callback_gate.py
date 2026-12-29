"""Exercise decoder callback shutdown and reconnect fencing without device I/O."""
from pathlib import Path
from subprocess import run
from tempfile import TemporaryDirectory

with TemporaryDirectory() as folder:
    src = Path("tests/callback_gate.cpp")
    exe = Path(folder) / "callback_gate"
    run(["clang++", "-std=c++17", "-O1", "-fsanitize=address,undefined",
         "-fno-sanitize-recover=all", "-I.", str(src), "-o", str(exe)], check=True)
    run([str(exe)], check=True)

print("PASS: callback shutdown fence, prior-generation rejection, and 100000 synthetic reopen cycles")
