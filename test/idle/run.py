"""Exercise the target's actual transmit scheduler against a complete walk."""
from pathlib import Path
import os
import subprocess
import tempfile

here = Path(__file__).resolve().parent
src = (here.parents[1] / "rtlplayground.c").read_text()
first = src.index("void handle_tx(void)\n{")
last = src.index("\n}", first) + 2
with tempfile.TemporaryDirectory() as directory:
    work = Path(directory)
    (work / "tx.inc").write_text(src[first:last] + "\n")
    exe = work / "idle"
    subprocess.run([os.environ.get("CC", "gcc"), "-std=c11", "-g", "-O1",
                    "-Wall", "-Wextra", "-Werror", "-fsanitize=address,undefined",
                    "-fno-sanitize-recover=undefined", "-fno-omit-frame-pointer", "-no-pie",
                    "-I", directory, here / "test_idle.c", "-o", exe], check=True)
    subprocess.run([exe], check=True)
