/* Compare the driver's byte operations against a whole-register mask. */
#include <assert.h>
#include <stdio.h>
#include "rtl837x_common.h"
#include "rtl837x_regs.h"
#include "rtl837x_storm.h"
#include "machine.h"
#include "hw_mock.h"

static void exercise(unsigned port, unsigned type, unsigned pps, uint32_t before)
{
	unsigned meter = 24 + 4 * port + type;
	unsigned shift = (port % 5) * 6;
	uint32_t expected = (before & ~(63u << shift)) | (meter << shift);
	uint16_t row = RTL837X_STORM_MIDX + 8 * type + 4 * (port / 5);
	uint16_t control = RTL837X_STORM_CTRL + 4 * type;
	uint32_t enabled = 1u << port;

	hw_reg_set(row, before);
	hw_reg_set(control, ~enabled);
	storm_set(port, type, 12345, pps);
	assert(hw_reg_get(row) == expected);
	assert(hw_reg_get(control) == UINT32_MAX);
	assert(hw_reg_get(RTL837X_METER_RATE + 4 * meter) == 12345);
	assert(hw_reg_get(RTL837X_METER_BURST + 4 * meter) == (pps ? 12345 : 0x2000));
	storm_off(port, type);
	assert(hw_reg_get(control) == ~enabled);
	assert(hw_reg_get(row) == expected);
}

int main(void)
{
	for (unsigned p = MACHINE_MIN_PORT; p <= MACHINE_MAX_PORT; p++)
		for (unsigned t = 0; t < STORM_TYPES; t++)
			for (unsigned pps = 0; pps <= 1; pps++) {
				exercise(p, t, pps, 0);
				exercise(p, t, pps, UINT32_MAX);
				exercise(p, t, pps, 0xa55ac33c);
			}

	hw_reset();
	storm_set(MACHINE_MIN_PORT, STORM_TYPES, 1, 0);
	storm_off(MACHINE_MIN_PORT, STORM_TYPES);
	storm_set(MACHINE_MAX_PORT + 1, 0, 1, 1);
	storm_off(MACHINE_MAX_PORT + 1, 0);
	storm_set((uint8_t)(MACHINE_MIN_PORT - 1), 0, 1, 1);
	storm_off((uint8_t)(MACHINE_MIN_PORT - 1), 0);
	assert(!hw_reads && !hw_writes);
	puts("PASS storm meter isolation, reserved bits and invalid ports and classes");
	return 0;
}
