"""Run the real transmit DMA, output and uIP split paths on a mock NIC."""
from pathlib import Path
import os
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
main = (root / "rtlplayground.c").read_text()
nic = (root / "rtl837x_nic.c").read_text()

def part(source, start, end):
    first = source.index(start)
    return source[first:source.index(end, first)] + "\n"

prefix = r"""
#include <assert.h>
#include <stdio.h>
#include "rtl837x_common.h"
#include "rtl837x_regs.h"
#include "rtl837x_nic.h"
#include "uip.h"
#include "uip_arp.h"
#include "uip-split.h"

uint8_t uip_buf[UIP_CONF_BUFFER_ALLOC_SIZE], uip_acc32[4], tx_seq, sfr_data[4];
uint16_t uip_len, management_vlan;
bool frame_tagged;
static uint16_t SFR_NIC_DATA_U16LE, SFR_NIC_RING_U16LE;
static uint8_t ctrl;
static unsigned starts, reads, commands, warnings, timeout, polls, clear_on;

static uint8_t *control(void)
{
    if (polls == 1) {
        const unsigned pad = frame_tagged ? 0 : VLAN_TAG_SIZE;
        assert(SFR_NIC_DATA_U16LE == (uint16_t)(uintptr_t)(uip_buf + pad));
        assert(SFR_NIC_RING_U16LE == (0x8000 | (starts << 3)));
        assert(ctrl == (uip_len + VLAN_TAG_SIZE - pad + 15) / 8);
    }
    if (polls++ == clear_on && starts != timeout) ctrl = 0;
    return &ctrl;
}
#define SFR_NIC_CTRL (*control())

void print_string(const char *msg)
{
    assert(strstr(msg, "TX transfer did not complete") && polls == 65537);
    ++warnings;
}
void reg_read_m(uint16_t reg)
{
    if (reg == RTL837X_REG_CPU_TX_CURR_PKT) {
        polls = 0;
        sfr_data[3] = ++starts;
    } else {
        assert(reg == RTL837X_REG_NIC_TX_CURR_PKT && !ctrl);
        ++reads;
    }
}
#undef REG_SET
#define REG_SET(reg, value) do { \
    assert((reg) == RTL837X_REG_NIC_TXCMD && (value) == 1 && !ctrl); \
    ++commands; \
} while (0)

void uip_arp_out(void)
{
    struct uip_eth_hdr *eth = (void *)(uip_buf + RTL_FRAME_DESC_SIZE);
    eth->type = HTONS(UIP_ETHTYPE_IP);
    uip_len += sizeof(*eth);
}
void uip_add32(uint8_t *bytes, uint16_t inc)
{
    for (int i=3; i>=0; --i) {
        inc += bytes[i];
        uip_acc32[i] = inc;
        inc >>= 8;
    }
}
"""
cases = r"""
static void send(unsigned payload)
{
    struct uip_tcpip_hdr *ip = (void *)(uip_buf + UIP_LLH_LEN);
    ip->proto = UIP_PROTO_TCP;
    ip->tcpoffset = 0x50;
    uip_len = UIP_TCPIP_HLEN + payload;
    uip_split_output();
}

int main(void)
{
    for (unsigned tag=0; tag<2; ++tag) {
        management_vlan = tag ? 42 : 0;
        for (unsigned size=1; size<=1460; size+=1459) {
            for (timeout=1; timeout<=(size == 1 ? 1u : 2u); ++timeout) {
                starts = reads = commands = warnings = 0;
                clear_on = 1;
                send(size);
                assert(!uip_len && warnings == 1 && starts == timeout);
                assert(commands == timeout-1 && reads == commands);
                /* A subsequent reply completes on the final allowed poll. */
                clear_on = 65536;
                send(1460);
                assert(uip_len && warnings == 1 && starts == timeout+2);
                assert(commands == timeout+1 && reads == commands);
            }
        }
    }
    puts("PASS six TX timeouts, no stray command or tail, next reply completes");
}
"""
with tempfile.TemporaryDirectory() as tmp:
    driver = Path(tmp) / "nic_tx.c"
    tx = nic.rfind("\n", 0, nic.index("nic_tx_packet(")) + 1
    driver.write_text(prefix + nic[tx:nic.index("\n}", tx)] +
                      "\n}\n" + part(main, "#define DOT_1Q_TAG_SIZE", "void isr_timer0") +
                      part(main, "void tcpip_output(void)", "#define RX_BUDGET") + cases)
    flags = ("-std=gnu11 -g -O1 -Wall -Wextra -Werror -Wno-unknown-pragmas "
             "-Wno-pointer-sign -DRTLP_HOST_TEST -include test/sdcc_shim.h "
             "-Itest/stub -I. -Ihttpd -Iuip -fsanitize=address,undefined "
             "-fno-sanitize-recover=undefined -fno-omit-frame-pointer -no-pie")
    exe = Path(tmp) / "nic_tx"
    subprocess.run([os.environ.get("CC", "gcc"), *flags.split(), driver,
                    "uip/uip-split.c", "-o", exe], cwd=root, check=True)
    subprocess.run([exe], check=True)
