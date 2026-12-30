/* Test the transmit timer with two permanently connected ports. */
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
volatile uint32_t ticks;
bool lldp_enabled;
extern uint16_t lldp_logical_port_status;
const struct machine machine = {.machine_name = "LLDP", .log_to_phys_port = {1,2,3,4,5,6,7,8,9}};

static unsigned polls, sent;
void memcpyc(uint8_t *d, const uint8_t *s, uint16_t n) { memcpy(d,s,n); }
uint16_t strlen_x(const char *s) { return strlen(s); }
enum sds_type port_to_sds_usage(uint8_t p) { return SDS_EPHY; }
void reg_read(uint16_t addr) { SFR_DATA_0 = SFR_DATA_8 = 0; }
void phy_read(uint8_t port, uint8_t dev, uint16_t reg) { SFR_DATA_U16 = 0; }
void reg_read_m(uint16_t addr)
{
    memset(sfr_data, 0, sizeof sfr_data);
    if (addr == RTL837X_REG_LINKS_STS) {
        polls++;
        /* Keep both links up for either register view. */
        sfr_data[1] = sfr_data[3] = 0x30;
    }
}
void tcpip_output(void)
{
    const uint8_t *tag = uip_buf + RTL_FRAME_DESC_SIZE + 18;
    assert(!tag[0] && !(sent & tag[1]));
    sent |= tag[1];
}
static unsigned step(uint16_t enabled)
{
    sent = 0;
    lldp_logical_port_status = enabled;
    ticks += SYS_TICK_HZ;
    lldp_tick();
    return sent;
}
int main(void)
{
    lldp_enabled = true;
    lldp_init();
    for (unsigned i = 0; i < LLDP_FAST_TX_COUNT; i++)
        assert(step(0x30) == 0x30);
    assert(!step(0x10));
    assert(step(0x30) == 0x30);
    polls = 0;
    for (unsigned i = 0; i < 60; i++)
        assert(!step(0));
    assert(!polls);
    assert(step(0x10) == 0x10);
    puts("PASS fast restart on a live port and zero polls with no eligible ports");
}
