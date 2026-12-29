"""Check the end of packed code before fileadder places the web assets."""
from pathlib import Path
import subprocess
import sys
import tempfile

builder = Path(sys.argv[1]).resolve()


def check(bank, length, limit, expected):
    with tempfile.TemporaryDirectory() as tmp:
        src, dst = Path(tmp) / "code.img", Path(tmp) / "code.bin"
        # Same virtual addresses as the linker. Bank 1 starts at 0x14000.
        data = bytearray(0x4000 + bank * 0x10000 + length)
        data[0] = 2
        data[-1] = 0x5a
        src.write_bytes(data)
        args = [builder, "-i", src]
        if limit is not None:
            args.extend(["-l", limit])
        result = subprocess.run([*args, dst], capture_output=True, text=True)
        if expected:
            assert result.returncode == 0, result.stderr
            last = 0x4000 + (bank - 1) * 0xc000 + length - 1
            assert dst.read_bytes()[last] == 0x5a
        else:
            assert result.returncode != 0 and not dst.exists(), result.stdout
            assert "past packed code limit" in result.stderr, result.stderr


check(4, 0x5100, "262144", True)    # partial final bank
check(5, 0xc000, "0x40000", True)   # exact fit
check(5, 0xc000, "0x3ffff", False)  # one byte too large
check(6, 1, "262144", False)        # first byte in the web area
check(6, 1, "0x40001", True)        # limit is supplied by the build
check(6, 1, None, True)             # legacy command line
print("All six packed code boundary checks passed")
