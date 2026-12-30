"""Run python3 test/sfp/run.py [firmware-tree] with no physical I2C access."""
import os
from pathlib import Path
import subprocess
import sys
import tempfile

here = Path(__file__).resolve().parent
src = Path(sys.argv[1]).resolve() if len(sys.argv) > 1 else here.parents[1]
os.environ.setdefault('ASAN_OPTIONS', 'detect_leaks=0')
flags = '''
-std=gnu11 -g -O1 -Wall -Wextra -Werror -Wno-unused-parameter
-Wno-unknown-pragmas -Wno-pointer-sign -Wno-builtin-declaration-mismatch
-DRTLP_HOST_TEST -DMACHINE_CHIPSET=RTL8372 -DFRIENDLY_NAME="Hasivo"
-fsanitize=address,undefined -fno-sanitize-recover=undefined -fno-omit-frame-pointer
-ffunction-sections -fdata-sections -Wl,--gc-sections
-fno-pie -no-pie -include test/sdcc_shim.h -Itest/stub -I. -Imachine -Ihttpd -Iuip
'''.split()
with tempfile.TemporaryDirectory() as tmp:
    exe = Path(tmp) / 'sfp'
    subprocess.run(['gcc', *flags, here / 'test_sfp.c',
                    'machine/pcb/S600P-4G-1XTG-1SX.c', 'rtl837x_pins.c', '-o', exe],
                   cwd=src, check=True, timeout=45)
    subprocess.run([exe], cwd=src, check=True, timeout=10)
