"""Run the production RX loop control with one mock dispatch per frame."""
import os
from pathlib import Path
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
src = (root / 'rtlplayground.c').read_text()
start = src.index('#define RX_BUDGET')
body = src.index('// Check the amount of data available', start)
end = src.index('void handle_tx(', body)
tail = src.rindex('\n\t}', body, end)
# Keep the budget, condition, and loop exit in the production source.
# Replace packet I/O and protocol work with a synthetic tick per boundary.
code = """
#include <assert.h>
#include <stdint.h>
#include <stdbool.h>
#define __xdata
static volatile bool tick_pending;
static unsigned dispatched, arrival;
""" + src[start:body] + """
        if (++dispatched == arrival)
            tick_pending = true;
        assert(dispatched <= 4);
""" + src[tail:end] + """
int main(void)
{
    for (arrival = 0; arrival <= 5; ++arrival) {
        dispatched = 0;
        tick_pending = arrival == 0;
        handle_rx();
        unsigned want = arrival == 0 ? 1 : arrival > 4 ? 4 : arrival;
        assert(dispatched == want && tick_pending == (arrival <= 4));
    }
    return 0;
}
"""
with tempfile.TemporaryDirectory() as d:
    exe = Path(d) / 'budget'
    subprocess.run([os.environ.get('CC', 'cc'), '-std=c11', '-Wall', '-Wextra',
                    '-Werror', '-x', 'c', '-', '-o', exe],
                   input=code, text=True, check=True)
    subprocess.run([exe], check=True)
print('PASS RX progress with tick on entry, arrivals after frames 1-4 and full budget')
