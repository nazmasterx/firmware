"""Compile the exact firmware XDATA copy loop, not the host's libc version."""
import os
from pathlib import Path
import subprocess
import tempfile

here = Path(__file__).resolve().parent
src = (here.parents[1] / "rtlplayground.c").read_text()
start = src.index("void memcpy(")
stop = src.index("\n}", start) + 2
body = src[start:stop].replace("void memcpy(", "void xcopy(", 1)
with tempfile.TemporaryDirectory() as directory:
    work = Path(directory)
    (work / "copy.inc").write_text(body + "\n")
    exe = work / "copy"
    subprocess.run([os.environ.get("CC", "gcc"), "-std=c11", "-g", "-O2",
                    "-Wall", "-Wextra", "-Werror", "-fsanitize=address,undefined",
                    "-fno-sanitize-recover=undefined", "-fno-omit-frame-pointer", "-no-pie",
                    "-I", directory, here / "test_copy.c", "-o", exe], check=True)
    subprocess.run([exe], check=True)
