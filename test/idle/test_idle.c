/* The link-layer send deliberately leaves a nonzero length. A skipped
 * slot must never cause a second send or suppress an active callback. */
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define UIP_CONNS 1
#define UIP_UDP_CONNS 10
static struct { uint16_t lport; } uip_udp_conns[UIP_UDP_CONNS];
static struct trace {
    uint16_t len, ports[UIP_UDP_CONNS];
    uint8_t slot, tcp, splits, arp, sends, callbacks, flags;
    uint8_t order[UIP_UDP_CONNS], output[UIP_UDP_CONNS];
} trace;
#define uip_len trace.len
static unsigned dispatches, mutate, with_tcp;

static void uip_periodic(uint8_t i)
{
    assert(!i);
    trace.tcp++;
    uip_len = with_tcp ? 100 : 0;
}
static void uip_split_output(void) { trace.splits++; }

static void uip_udp_periodic(uint8_t i)
{
    dispatches++;
    trace.slot = i;
    trace.flags = 0;
    uip_len = 0;
    if (!uip_udp_conns[i].lport) return;
    trace.order[trace.callbacks++] = i;
    trace.flags = 1;
    if (mutate && i + 1 < UIP_UDP_CONNS) {
        uint16_t *next = &uip_udp_conns[i+1].lport;
        *next = *next ? 0 : 0x100;
    }
    if ((i + with_tcp) & 1) uip_len = 40 + i;
}
static void uip_arp_out(void) { trace.arp++; }
static void tcpip_output(void) { trace.output[trace.sends++] = trace.slot; }

#include "tx.inc"

static void reference(void)
{
    uip_periodic(0);
    if (uip_len) uip_split_output();
    for (uint8_t i = 0; i < UIP_UDP_CONNS; i++) {
        uip_udp_periodic(i);
        if (uip_len) {
            uip_arp_out();
            tcpip_output();
        }
    }
}

static void run(unsigned mask, void (*tick)(void))
{
    memset(&trace, 0, sizeof trace);
    uip_len = 1500;
    dispatches = 0;
    for (unsigned i = 0; i < UIP_UDP_CONNS; i++)
        uip_udp_conns[i].lport = (mask >> i) & 1 ? (i & 1 ? 1 : 0x100) : 0;
    tick();
    for (unsigned i = 0; i < UIP_UDP_CONNS; i++)
        trace.ports[i] = uip_udp_conns[i].lport;
}

int main(void)
{
    for (mutate = 0; mutate <= 1; mutate++) {
        for (with_tcp = 0; with_tcp <= 1; with_tcp++) {
            for (unsigned mask = 0; mask < 1u << UIP_UDP_CONNS; mask++) {
                run(mask, reference);
                assert(dispatches == UIP_UDP_CONNS);
                struct trace expected;
                memcpy(&expected, &trace, sizeof trace);
                run(mask, handle_tx);
                assert(!memcmp(&expected, &trace, sizeof trace));
                assert(dispatches == (unsigned)trace.callbacks + !trace.ports[UIP_UDP_CONNS-1]);
                assert(trace.tcp == 1 && trace.splits == with_tcp);
            }
        }
    }
    puts("PASS 4096 ticks, 1024 slot masks with TCP sends and dynamic UDP bind/release");
    puts("PASS empty walk 10 -> 1 UDP dispatch, same final slot, flags, length, callbacks and output");
}
