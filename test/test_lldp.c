/* Inspect the emitted frames, including the switch CPU destination tag. */
#include <assert.h>
#include <stdio.h>
#include "rtl837x_common.h"
#include "uip.h"
#include "machine.h"
#include "rtl837x_lldp.h"
#include "rtl837x_regs.h"

uint8_t uip_buf[UIP_CONF_BUFFER_ALLOC_SIZE], sfr_data[4];
uint16_t uip_len;
struct uip_eth_addr uip_ethaddr = {{2,0,0,0,0,1}};
uip_ipaddr_t uip_hostaddr;
char hostname[24] = "test", port_names[9][PORT_NAME_SIZE];
volatile uint8_t SFR_DATA_8, SFR_DATA_0;
volatile uint16_t SFR_DATA_U16;
extern uint16_t lldp_logical_port_status;
const struct machine machine = {
    .machine_name = "LLDP",
#if MACHINE_CHIPSET == RTL8372
    .log_to_phys_port = {NOP,NOP,NOP,6,1,2,3,4,5}
#else
    .log_to_phys_port = {1,2,3,4,5,6,7,8,9}
#endif
};

static unsigned reads, lag_reads, shutdown;
static uint16_t members[4], sent;
void memcpyc(uint8_t *d, const uint8_t *s, uint16_t n) { memcpy(d, s, n); }
uint16_t strlen_x(const char *s) { return strlen(s); }
enum sds_type port_to_sds_usage(uint8_t p) { return p == 8 ? SDS_SFP : SDS_EPHY; }


void reg_read(uint16_t addr)
{
    unsigned group = (addr - RTL837X_TRK_MBR_CTRL_BASE) / 4;
    assert(group < 4);
    reads++;
    lag_reads++;
    SFR_DATA_0 = members[group];
    SFR_DATA_8 = members[group] >> 8;
}
void phy_read(uint8_t port, uint8_t dev, uint16_t reg)
{
    reads++;
    SFR_DATA_U16 = 0;
}
void reg_read_m(uint16_t addr)
{
    reads++;
    memset(sfr_data, 0, 4);
    SFR_DATA_U16 = 1518;
    if (addr == RTL837X_REG_LINKS_89) sfr_data[3] = 2;
    else if (addr >= RTL837x_PVID_BASE_REG && addr <= RTL837x_PVID_BASE_REG + 16) {
        /* Both PVIDs in the shared word are VLAN 20. */
        sfr_data[1] = 1;
        sfr_data[2] = 0x40;
        sfr_data[3] = 20;
    }
}

static unsigned be16(const uint8_t *p) { return p[0]*256u + p[1]; }

void tcpip_output(void)
{
    const uint8_t *frame = uip_buf + RTL_FRAME_DESC_SIZE, *p = frame + 22, *end = frame + uip_len;
    uint16_t mask = be16(frame + 18);
    unsigned port, flags = 0;
    assert(mask && !(sent & mask) && be16(frame + 20) == 0x88cc);
    for (port = MACHINE_MIN_PORT; port <= MACHINE_MAX_PORT; port++)
        if (mask == PORT_BIT(port)) break;
    assert(port <= MACHINE_MAX_PORT);
    sent |= mask;
    for (;;) {
        assert(p + 2 <= end);
        unsigned type = be16(p) >> 9, n = be16(p) & 511;
        p += 2;
        assert(p + n <= end);
        if (!type) { assert(!n); break; }
        if (type == 1) {
            assert(n == 7 && *p == 4 && !memcmp(p+1, uip_ethaddr.addr, 6));
            flags |= 1;
        } else if (type == 2) {
            assert(n == 7 && !memcmp(p, "\005Port ", 6) && p[6] == '0' + machine.log_to_phys_port[port]);
            flags |= 2;
        } else if (type == 3) {
            assert(n == 2 && be16(p) == (shutdown ? 0 : 120));
            flags |= 4;
        } else if (type == 127 && n >= 4 && !memcmp(p, "\x00\x12\x0f\x03", 4)) {
            unsigned id = 0;
            for (unsigned g = 0; g < 4; g++)
                if (members[g] & mask) { id = g + 1; break; }
            assert(n == 9 && p[4] == (id ? 3 : 1) && !p[5] && !p[6] && !p[7] && p[8] == id);
            flags |= 8;
        } else if (type == 127 && n >= 4 && !memcmp(p, "\x00\x80\xc2\x01", 4)) {
            assert(n == 6 && be16(p + 4) == 20);
            flags |= 16;
        }
        p += n;
    }
    assert(flags == (shutdown ? 7u : 31u));
}

static void send_mask(uint16_t ports)
{
    reads = lag_reads = sent = 0;
    lldp_logical_port_status = ports;
    if (shutdown) lldp_shutdown(ports);
    else lldp_send();
}

int main(void)
{
    const uint16_t all = MACHINE_MIN_PORT ? PMASK_6 : PMASK_9;
    const uint16_t pair = PORT_BIT(4) | PORT_BIT(8);
    send_mask(0xffff);
    printf("LLDP: %d ports, %u membership reads, %u total reads\n",
           MACHINE_MAX_PORT - MACHINE_MIN_PORT + 1, lag_reads, reads);
    fflush(stdout);
    assert(sent == all && lag_reads == 4);
    send_mask(0);
    assert(!reads && !sent);
    members[0] = pair;
    send_mask(pair);
    assert(sent == pair && lag_reads == 1);
    members[0] = 0;
    members[2] = pair;
    send_mask(PORT_BIT(8));
    assert(sent == PORT_BIT(8) && lag_reads == 3);
    send_mask(all);
    assert(sent == all && lag_reads == 4);
    /* Changing groups between sends must never reuse a previous sweep. */
    for (unsigned g = 0; g < 4; ++g) {
        memset(members, 0, sizeof members);
        members[g] = pair;
        send_mask(pair);
        assert(sent == pair && lag_reads == g + 1);
    }
    members[0] = PORT_BIT(4);
    members[1] = pair;
    send_mask(pair);
    assert(sent == pair && lag_reads == 2);
    shutdown = 1;
    send_mask(pair);
    assert(sent == pair && !reads);
    puts("PASS LLDP port IDs, PVIDs, changing and overlapping groups, empty set and TTL-zero withdrawal");
    return 0;
}
