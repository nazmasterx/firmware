"""Exercise imagebuilder with sparse linker images and known packed offsets."""
from pathlib import Path
import subprocess
import sys
import tempfile

builder = Path(sys.argv[1]).resolve()


def check(offset, limit, expected, value=0x5a):
    """Place one byte at offset and expect a packed address or a diagnostic."""
    with tempfile.TemporaryDirectory() as tmp:
        src, dst = Path(tmp) / "code.img", Path(tmp) / "code.bin"
        with src.open("wb") as image:
            image.write(b"\x02")  # LJMP
            image.seek(offset)
            image.write(bytes([value]))
            if 0x3ffd <= offset < 0x4000:
                image.truncate(0x4000)

        args = [builder]
        if limit is not None:
            args.extend(["-l", limit])
        result = subprocess.run([*args, "-i", src, dst], capture_output=True, text=True)
        log = result.stdout + result.stderr
        if isinstance(expected, str):
            assert result.returncode > 0 and expected in log, log
            assert not dst.exists(), log
        else:
            assert result.returncode == 0, log
            assert dst.read_bytes()[expected] == value, log


# Bank 0 shifts forward by two bytes for the header.
check(0x100, "0x4000", "Incomplete bank 0")
check(0x3ffd, "0x4000", 0x3fff)
check(0x3ffe, "0x4000", "Bank 0: code segment too large at 0x3ffe")
check(0x3fff, "0x4000", "Bank 0: code segment too large at 0x3fff")

# Gaps and output padding do not count towards the packed limit.
check(0x490ff, "262144", 0x2d0ff)
check(0x5ffff, "0x40000", 0x3ffff)
check(0x5ffff, "0x3ffff", "Bank 5 ends at 0x40000, past packed code limit 0x3ffff")
check(0x60000, "262144", "Bank 5: code segment too large at 0x60000")
check(0x64000, "262144", "Bank 6 ends at 0x40001, past packed code limit 0x40000")
check(0x64000, "262144", "past packed code limit", value=0)
check(0x64000, "262145", 0x40000)
check(0x64000, None, 0x40000)  # Legacy invocation
check(0x3fffff, "0x400000", 0x2f7fff)  # Last byte of the 4 MiB input

check(0x400000, "0x400000", "File too large")  # One byte past the input ceiling
check(0x3f3fff, "0x400000", "Bank 62: code segment too large at 0x3f3fff")

for invalid in ("", "-1", "123junk", "0x3fff", "0x400001"):
    check(0x3ffd, invalid, "Invalid packed code limit")

print("All 20 imagebuilder boundary checks passed")
