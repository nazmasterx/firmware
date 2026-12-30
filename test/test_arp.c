/* Exercise actual IP input, ARP cache replacement and Ethernet output.
 * Include the implementation so the test can also check slot uniqueness. */
#include <assert.h>
#include <stdio.h>
#include <stdint.h>
#include "rtl837x_common.h"
#include "uip/uip_arp.c"

uint8_t uip_buf[UIP_CONF_BUFFER_ALLOC_SIZE];
uint16_t uip_len;
uip_ipaddr_t uip_hostaddr, uip_netmask, uip_draddr;
struct uip_eth_addr uip_ethaddr = {{2, 0, 0, 0, 0, 1}};
void *uip_appdata;
void print_string(const char *p) { (void)p; }
void memcpyc(uint8_t *d, const uint8_t *s, uint16_t n) { memcpy(d, s, n); }

static void moved_peer(void)
{
    uip_ipaddr_t peer;
    uip_ipaddr(uip_hostaddr, 10, 2, 3, 4);
    uip_ipaddr(uip_netmask, 255, 0, 0, 0);
    uip_ipaddr(peer, 10, 1, 0, 0);
    uip_arp_init();
    for (unsigned change = 0; change < 32; change++) {
        memset(uip_buf, 0, sizeof uip_buf);
        struct uip_eth_addr mac = {{2, 10, 1, 0, 0, change}};
        BUF->ethhdr.src = mac;
        memcpy(IPBUF->srcipaddr, peer, 4);
        uip_arp_ipin();
        assert(uip_arp_has(peer));
        memcpy(IPBUF->destipaddr, peer, 4);
        uip_len = 40;
        uip_arp_out();
        assert(IPBUF->ethhdr.type == HTONS(UIP_ETHTYPE_IP));
        assert(!memcmp(IPBUF->ethhdr.dest.addr, mac.addr, 6));
        for (unsigned j = 1; j < UIP_ARPTAB_SIZE; j++)
            assert(!(arp_table[j].ipaddr[0] | arp_table[j].ipaddr[1]));
        uip_arp_timer();
    }
    for (unsigned j = 1; j < UIP_ARP_MAXAGE; j++) {
        assert(uip_arp_has(peer));
        uip_arp_timer();
    }
    assert(!uip_arp_has(peer));
    puts("PASS peer movement, zero low word and exact expiry");
}

/* Independent reference: search for a match, then a hole, then oldest.
 * Compare every slot after each operation, including timer wrap. */
static struct arp_entry ref[UIP_ARPTAB_SIZE];
static void learn(uip_ipaddr_t peer, struct uip_eth_addr *mac)
{
    unsigned j;
    uip_arp_update(peer, mac);
    if (!(peer[0] | peer[1])) return;
    for (j = 0; j < UIP_ARPTAB_SIZE; j++)
        if (!memcmp(ref[j].ipaddr, peer, 4)) break;
    if (j == UIP_ARPTAB_SIZE)
        for (j = 0; j < UIP_ARPTAB_SIZE; j++)
            if (!(ref[j].ipaddr[0] | ref[j].ipaddr[1])) break;
    if (j == UIP_ARPTAB_SIZE) {
        j = 0;
        for (unsigned k = 1; k < UIP_ARPTAB_SIZE; k++)
            if ((uint8_t)(arptime - ref[k].time) > (uint8_t)(arptime - ref[j].time))
                j = k;
    }
    memcpy(ref[j].ipaddr, peer, 4);
    ref[j].ethaddr = *mac;
    ref[j].time = arptime;
}

int main(void)
{
    moved_peer();
    unsigned cases = 0;
    for (unsigned mask = 0; mask < 1u << UIP_ARPTAB_SIZE; mask++) {
        for (unsigned target = 0; target < UIP_ARPTAB_SIZE + 3; target++) {
            arptime = (uint8_t)mask;
            memset(ref, 0, sizeof ref);
            for (unsigned j = 0; j < UIP_ARPTAB_SIZE; j++) {
                if (!(mask & (1u << j))) continue;
                uip_ipaddr(ref[j].ipaddr, 10, j + 1, 0, j & 1);
                ref[j].ethaddr.addr[5] = j;
                ref[j].time = arptime - ((target + j) % 5);
            }
            memcpy(arp_table, ref, sizeof ref);
            uip_ipaddr_t peer;
            struct uip_eth_addr mac = {{2, 4, 6, 8, 10, 12}};
            uip_ipaddr(peer, 10, target + 1, 0, target & 1);
            if (target == UIP_ARPTAB_SIZE + 1) uip_ipaddr(peer, 0, 0, 0, 0);
            if (target == UIP_ARPTAB_SIZE + 2) uip_ipaddr(peer, 0, 0, 0, 7);
            learn(peer, &mac);
            assert(!memcmp(ref, arp_table, sizeof ref));
            cases++;
        }
    }
    uip_ipaddr_t zero = {0};
    uip_arp_init();
    assert(!uip_arp_has(zero));
    memcpy(IPBUF->destipaddr, zero, 4);
    uip_len = 40;
    uip_arp_out();
    assert(IPBUF->ethhdr.type == HTONS(UIP_ETHTYPE_ARP));
    printf("PASS %u ARP updates across all occupancy masks, holes, ties, rollover and zero words\n", cases);
    return 0;
}
