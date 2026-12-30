/* Capture and undo distinct PVIDs, including both ends of a partial pair. */
#include <stdint.h>
#include <stdio.h>
#include "rtl837x_common.h"
#include "rtl837x_port.h"
#include "machine.h"
#include "uip.h"
#include "mgmt_trial.h"
#include "dns.h"
#include "dhcp.h"
#include <test/hw_mock.h>
#include <test/support.h>

volatile uint32_t ticks;
struct dns_state dns_state;
extern struct dhcp_state dhcp_state;
void dhcp_start(void) { dhcp_state.state = DHCP_START; }
void dhcp_stop(void) { dhcp_state.state = DHCP_OFF; }

int main(void)
{
	const unsigned pairs = MACHINE_MAX_PORT / 2 - MACHINE_MIN_PORT / 2 + 1;
	const unsigned cases = 1u << (MACHINE_MAX_PORT - MACHINE_MIN_PORT + 1);
	unsigned long capture = 0, restore = 0, writes = 0;
	unsigned bad_capture = 0, bad_restore = 0, bad_words = 0;

	for (unsigned mask = 0; mask < cases; mask++) {
		uint32_t expected[5];
		unsigned changed = 0;
		hw_reset();
		env_reset();
		dhcp_state.state = DHCP_OFF;
		for (unsigned i = 0; i < 5; i++) {
			expected[i] = 0xa5abc123u ^ (0x010101u * i) ^ (mask << 5);
			hw_reg_set(RTL837x_PVID_BASE_REG + 4*i, expected[i]);
		}
		trial_begin();
		capture += hw_reads;
		if (!trial_id || hw_reads != pairs || hw_writes)
			bad_capture++;

		/* A trial owns only its ports. Change every other bit after
		 * capture, including the CPU PVID and the high bytes. */
		for (unsigned i = 0; i < 5; i++) {
			uint32_t dirty = 0;
			for (unsigned j = 0; j < 2; j++) {
				unsigned port = i*2 + j;
				uint32_t field = 0xfffu << (12*j);
				if (!MACHINE_PORT_VALID(port))
					expected[i] ^= field;
				else if (mask & (1u << (port - MACHINE_MIN_PORT)))
					dirty |= field;
			}
			expected[i] ^= 0xff000000u;
			hw_reg_set(RTL837x_PVID_BASE_REG + 4*i, expected[i] ^ dirty);
			if (dirty) changed++;
		}

		hw_reads = hw_writes = 0;
		trial_revert();
		restore += hw_reads;
		writes += hw_writes;
		if (trial_id || hw_reads != pairs || hw_writes != changed)
			bad_restore++;
		for (unsigned i = 0; i < 5; i++)
			if (hw_reg_get(RTL837x_PVID_BASE_REG + 4*i) != expected[i])
				bad_words++;
	}
	printf("Trial ports %d..%d, %u masks: %lu capture reads, %lu restore reads, %lu writes\n",
	       MACHINE_MIN_PORT, MACHINE_MAX_PORT, cases, capture, restore, writes);
	CHECK(!bad_capture, "one capture read per covered PVID pair, no writes");
	CHECK(!bad_restore, "one restore read per pair and one write only for each changed pair");
	CHECK(!bad_words, "distinct PVIDs restored, unrelated fields and CPU preserved");
	return tests_failed ? 1 : 0;
}
