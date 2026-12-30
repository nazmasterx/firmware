#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "rtl837x_common.h"
#include "rtl837x_port.h"
#include "uip.h"
#include "mgmt_trial.h"
#include "page_impl.h"
#include "dns.h"
#include "dhcp.h"
#include <test/hw_mock.h>
#include <test/support.h>

volatile uint32_t ticks;
struct dns_state dns_state;
extern struct dhcp_state dhcp_state;
extern uint16_t management_vlan, vlan_ptr, cmd_history_ptr, cmd_history_revision;
extern uint8_t vlan_names[], cmd_history[];
static int starts, stops;
void dhcp_start(void) { dhcp_state.state = DHCP_START; starts++; }
void dhcp_stop(void) { dhcp_state.state = DHCP_OFF; stops++; }

static int preview_matches(const char *header, const char *log)
{
	extern uint8_t outbuf[TCP_OUTBUF_SIZE];
	extern uint16_t slen;
	send_cmd_log();
	if (slen >= TCP_OUTBUF_SIZE)
		return 0;
	outbuf[slen] = 0;
	const char *body = strstr((char *)outbuf, "\r\n\r\n");
	return body && strstr((char *)outbuf, header) && !strcmp(body + 4, log);
}

int main(void)
{
	hw_reset();
	env_reset();
	ticks = 65530;
	dhcp_state.state = DHCP_OFF;
	port_pvid_set(0, 1);
	port_pvid_set(1, 7);
	vlan_settings.vlan = 7;
	vlan_settings.members = 3;
	vlan_settings.tagged = 1;
	vlan_create();
	uint32_t word = hw_vlan_word(7);
	memcpy(vlan_names, "007lab ", 8);
	vlan_ptr = 7;
	cmd_history[0] = 'x';
	cmd_history_ptr = 1;
	dns_state.server[0][0] = 10;
	uip_hostaddr[0] = 88;
	uip_netmask[0] = 255;
	uip_draddr[0] = 11;
	trial_begin();
	CHECK(trial_record_vlan(7), "track old membership");
	vlan_delete(7);
	CHECK(trial_record_vlan(7), "a second edit keeps the first checkpoint");
	CHECK(trial_record_vlan(42), "track creation");
	vlan_settings.vlan = 42;
	vlan_create();
	port_pvid_set(0, 42);
	port_pvid_set(1, 42);
	management_vlan = 42;
	cmd_history_ptr = 4;
	cmd_history_revision = 123;
	cmd_history[0] = 'y';
	CHECK(preview_matches("X-Log-Revision: 123\r\n", "y"), "preview during trial");
	uip_hostaddr[0] = uip_netmask[0] = uip_draddr[0] = 9;
	dns_state.server[0][0] = 1;
	dhcp_state.state = DHCP_START;
	ticks += 90 * SYS_TICK_HZ - 1;
	trial_poll();
	CHECK(trial_id && !hw_vlan_word(7) && hw_vlan_word(42), "one tick before expiry");
	ticks++;
	trial_poll();
	CHECK(!trial_id && hw_vlan_word(7) == word && !hw_vlan_word(42), "expiry across timer wrap restores VLAN words");
	CHECK(management_vlan == 1 && port_pvid_get(0) == 1 && port_pvid_get(1) == 7, "management and port VIDs");
	CHECK(vlan_ptr == 7 && !strcmp((char *)vlan_names, "007lab "), "name table restored");
	CHECK(cmd_history_ptr == 1 && cmd_history[0] == 'x', "unsaved edits preserved");
	CHECK(preview_matches("X-Log-Revision: 124\r\n", "x"), "timeout invalidates the pending preview");
	CHECK(uip_hostaddr[0] == 88 && uip_netmask[0] == 255 && uip_draddr[0] == 11, "IP settings restored");
	CHECK(dns_state.server[0][0] == 10 && stops == 1 && !starts, "temporary DHCP stopped");
	dhcp_state.state = DHCP_START;
	trial_begin();
	for (int i = 1; i <= 64; i++)
		CHECK(trial_record_vlan(i), "checkpoint has room");
	CHECK(!trial_record_vlan(65) && trial_record_vlan(1), "bounded without losing previous edits");
	cmd_history_revision = 65000;
	trial_revert();
	CHECK(cmd_history_revision == 1, "manual revert wraps the revision within the parser range");
	trial_revert();
	CHECK(cmd_history_revision == 1, "no change on redundant revert");
	CHECK(starts == 1 && stops == 2, "original DHCP client restarted");
	trial_begin();
	uip_hostaddr[0] = 123;
	trial_id = 0;
	ticks += 91 * SYS_TICK_HZ;
	trial_poll();
	CHECK(uip_hostaddr[0] == 123, "confirmed changes survive deadline");
	CHECK(cmd_history_revision == 1, "no change on confirmed trial expiry");
	printf("%d management checks, %d failed\n", tests_run, tests_failed);
	return tests_failed ? 1 : 0;
}
