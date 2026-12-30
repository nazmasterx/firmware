/* A single RAM checkpoint for a network edit. No flash writes or reboot. */
#ifdef RTLP_HOST_TEST
#include <string.h>
#endif
#include "rtl837x_common.h"
#include "rtl837x_port.h"
#include "machine.h"
#include "uip.h"
#include "timer.h"
#include "dns.h"
#include "dhcp.h"
#include "mgmt_trial.h"

#pragma codeseg BANK4
#pragma constseg BANK4

extern __xdata struct dhcp_state dhcp_state;
extern __xdata uint16_t management_vlan, vlan_ptr, cmd_history_ptr;
extern __xdata uint8_t vlan_names[VLAN_NAMES_SIZE], cmd_history[CMD_HISTORY_SIZE];
extern volatile __xdata uint8_t sfr_data[4];

#define MAX_TRIAL_VLANS 64
#define FIRST_PAIR (MACHINE_MIN_PORT / 2)
#define LAST_PAIR  (MACHINE_MAX_PORT / 2)
static __xdata struct {
	uint8_t word[4];
	uint16_t vid;
} saved_vlan[MAX_TRIAL_VLANS];
static __xdata struct {
	uint8_t count, dhcp;
	uint16_t mgmt, names_len, log_pos;
	uint8_t pvid[LAST_PAIR - FIRST_PAIR + 1][3];
	uint8_t ip[4], mask[4], gw[4], dns[8];
	char name[sizeof(hostname)];
	uint8_t names[VLAN_NAMES_SIZE], log[CMD_HISTORY_SIZE];
	struct timer deadline;
} saved;

__xdata uint16_t trial_id = 0;
static __xdata uint16_t sequence = 0;

/* Each word has two distinct 12-bit PVIDs in its low three bytes.
 * Keep the packed layout, so a rollback can restore both in one write.
 * Always take the high byte and any non-user neighbour from the live word. */
static void trial_pvids(bool restore)
{
	for (uint8_t i = FIRST_PAIR; i <= LAST_PAIR; i++) {
		uint16_t reg = RTL837x_PVID_BASE_REG + (i << 2);
		__xdata uint8_t *pair = saved.pvid[i - FIRST_PAIR];
		reg_read_m(reg);
		if (!restore) {
			pair[0] = sfr_data[1];
			pair[1] = sfr_data[2];
			pair[2] = sfr_data[3];
			continue;
		}

		uint8_t hi = pair[0], mid = pair[1], lo = pair[2];
#if MACHINE_MIN_PORT & 1
		if (i == FIRST_PAIR) {
			lo = sfr_data[3];
			mid = (mid & 0xf0) | (sfr_data[2] & 0x0f);
		}
#endif
#if !(MACHINE_MAX_PORT & 1)
		if (i == LAST_PAIR) {
			hi = sfr_data[1];
			mid = (mid & 0x0f) | (sfr_data[2] & 0xf0);
		}
#endif
		if (hi == sfr_data[1] && mid == sfr_data[2] && lo == sfr_data[3])
			continue;
		sfr_data[1] = hi;
		sfr_data[2] = mid;
		sfr_data[3] = lo;
		reg_write_m(reg);
	}
}

void trial_begin(void) __banked
{
	saved.count = 0;
	saved.mgmt = management_vlan;
	saved.dhcp = dhcp_state.state != DHCP_OFF;
	memcpy(saved.ip, uip_hostaddr, 4);
	memcpy(saved.mask, uip_netmask, 4);
	memcpy(saved.gw, uip_draddr, 4);
	memcpy(saved.dns, dns_state.server, sizeof(saved.dns));
	memcpy(saved.name, hostname, sizeof(hostname));
	trial_pvids(false);
	saved.names_len = vlan_ptr;
	memcpy(saved.names, vlan_names, vlan_ptr + 1);
	saved.log_pos = cmd_history_ptr;
	memcpy(saved.log, cmd_history, sizeof(saved.log));
	if (!++sequence)
		sequence = 1;
	trial_id = sequence;
	timer_set(&saved.deadline, 90U * SYS_TICK_HZ);
}

/* Called before the first write to each VID, including creates/deletes. */
uint8_t trial_record_vlan(uint16_t vid) __banked
{
	__xdata uint8_t i;
	for (i = 0; i < saved.count; i++)
		if (saved_vlan[i].vid == vid)
			return 1;
	if (i == MAX_TRIAL_VLANS || vlan_get(vid))
		return 0;
	saved_vlan[i].vid = vid;
	for (uint8_t j = 0; j < 4; j++)
		saved_vlan[i].word[j] = sfr_data[j];
	saved.count++;
	return 1;
}

void trial_revert(void) __banked
{
	if (!trial_id)
		return;
	if (dhcp_state.state != DHCP_OFF)
		dhcp_stop();
	if (management_vlan != saved.mgmt)
		port_l2_static_mgmt(uip_ethaddr.addr, management_vlan, true);
	while (saved.count) {
		saved.count--;
		trial_write_vlan(saved_vlan[saved.count].vid, saved_vlan[saved.count].word);
	}
	trial_pvids(true);
	vlan_ptr = saved.names_len;
	memcpy(vlan_names, saved.names, vlan_ptr + 1);
	if (management_vlan != saved.mgmt) {
		management_vlan = saved.mgmt;
		port_l2_static_mgmt(uip_ethaddr.addr, management_vlan, false);
	}
	memcpy(uip_hostaddr, saved.ip, 4);
	memcpy(uip_netmask, saved.mask, 4);
	memcpy(uip_draddr, saved.gw, 4);
	memcpy(dns_state.server, saved.dns, sizeof(saved.dns));
	memcpy(hostname, saved.name, sizeof(hostname));
	cmd_history_ptr = saved.log_pos;
	memcpy(cmd_history, saved.log, sizeof(saved.log));
	trial_id = 0;
	if (saved.dhcp)
		dhcp_start();
	print_string("Management changes reverted\n");
}

void trial_poll(void) __banked
{
	if (trial_id && timer_expired(&saved.deadline))
		trial_revert();
}
