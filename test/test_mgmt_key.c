/* The L2 search status and outputs persist after an ignored bus write.
 * Exercise the real removal path with a stale operand or a stale hit. */
#include <stdint.h>
#include <stdio.h>
#include "rtl837x_common.h"
#include "rtl837x_regs.h"
#include "rtl837x_sfr.h"
#include "rtl837x_port.h"
#include <test/hw_mock.h>
#include <test/support.h>

static uint16_t ignore;
static unsigned writes;
void __real_reg_write(uint16_t reg);
void __wrap_reg_write(uint16_t reg)
{
	if (reg == ignore) {
		ignore = 0;
		return;
	}
	if (reg == RTL837X_TBL_CTRL && (SFR_DATA_0 & TBL_WRITE))
		writes++;
	__real_reg_write(reg);
}

int main(void)
{
	uint8_t mac[] = { 2, 4, 6, 8, 10, 12 };
	unsigned mismatches = 0;
	for (unsigned i = 0; i < 8; i++) {
		uint8_t peer[6];
		memcpy(peer, mac, sizeof(peer));
		uint16_t vid = 0xabc;
		if (i < 6) peer[i] ^= 2;
		else vid ^= i == 6 ? 0x100 : 1;
		hw_reset();
		hw_l2_put(17, mac, 0xabc, CPU_LOGICAL_PORT, true);
		hw_l2_put(28, peer, vid, 3, false);
		const struct hw_l2 *other = hw_l2_find(peer, vid);
		hw_reg_set(RTL837x_TBL_DATA_IN_A, other->a);
		hw_reg_set(RTL837x_TBL_DATA_IN_B, other->b);
		writes = 0;
		ignore = i >= 2 && i < 6 ? RTL837x_TBL_DATA_IN_A : RTL837x_TBL_DATA_IN_B;
		port_l2_static_mgmt(mac, 0xabc, true);
		if (ignore || writes || !hw_l2_find(peer, vid) || !hw_l2_find(mac, 0xabc))
			mismatches++;
	}
	printf("Mismatched keys followed by a clear or a missing entry: %u/8\n", mismatches);
	CHECK(!mismatches, "a mismatched MAC or VID cannot dispatch CLEAR");

	hw_reset();
	hw_l2_put(17, mac, 1, CPU_LOGICAL_PORT, true);
	hw_l2_put(28, mac, 55, 3, false);
	/* A stale hit refers to the same key before relocation to slot 17. */
	const struct hw_l2 *pin = hw_l2_find(mac, 1);
	hw_reg_set(RTL837x_TBL_DATA_0, 0x1000 | 28);
	hw_reg_set(RTL837x_L2_DATA_OUT_A, pin->a);
	hw_reg_set(RTL837x_L2_DATA_OUT_B, pin->b);
	ignore = RTL837X_TBL_CTRL;
	port_l2_static_mgmt(mac, 0, true);
	CHECK(!ignore && (hw_reg_get(RTL837X_TBL_CTRL) >> 16) == 17 &&
	      hw_l2_find(mac,55) && !hw_l2_find(mac,1),
	      "one lost lookup cannot clear the previous slot, including VID 0 alias");
	return tests_failed != 0;
}
