#include <stdint.h>
#include "rtl837x_common.h"
#include "rtl837x_sfr.h"
#include "rtl837x_regs.h"
#include "rtl837x_storm.h"
#include "machine.h"

#pragma codeseg BANK3
#pragma constseg BANK3

extern __code const struct machine machine;
extern __xdata uint8_t sfr_data[4];

__code const char * __code const storm_names[STORM_TYPES] = { " bcast ", " mcast ", " ucast ", " umcast " };

void storm_set(uint8_t port, __xdata uint8_t type, __xdata uint32_t rate, __xdata uint8_t pps) __banked
{
	__xdata uint8_t idx = STORM_METER(port, type);
	__xdata uint8_t row = (type << 1) | (port >= 5 ? 1 : 0);
	__xdata uint8_t * __xdata r = (uint8_t *)&rate;

	if (!MACHINE_PORT_VALID(port) || type >= STORM_TYPES)
		return;

	sfr_data[0] = 0;
	sfr_data[1] = r[2];
	sfr_data[2] = r[1];
	sfr_data[3] = r[0];
	reg_write_m(RTL837X_METER_RATE + (idx << 2));

	if (!pps) {
		sfr_data[1] = 0;
		sfr_data[2] = 0x20;
		sfr_data[3] = 0;
	}
	reg_write_m(RTL837X_METER_BURST + (idx << 2));

	if (pps)
		reg_bit_set(RTL837X_METER_MODE + ((idx >> 5) << 2), idx & 0x1f);
	else
		reg_bit_clear(RTL837X_METER_MODE + ((idx >> 5) << 2), idx & 0x1f);

	/* Each row shares five six-bit selectors and two reserved bits.
	 * Ports at offsets 1 and 2 straddle adjacent bytes. */
	reg_read_m(RTL837X_STORM_MIDX + (row << 2));
	switch (port % 5) {
	case 0:
		sfr_mask_data(0, 0x3f, idx);
		break;
	case 1:
		sfr_mask_data(0, 0xc0, idx << 6);
		sfr_mask_data(1, 0x0f, idx >> 2);
		break;
	case 2:
		sfr_mask_data(1, 0xf0, idx << 4);
		sfr_mask_data(2, 0x03, idx >> 4);
		break;
	case 3:
		sfr_mask_data(2, 0xfc, idx << 2);
		break;
	default:
		sfr_mask_data(3, 0x3f, idx);
	}
	reg_write_m(RTL837X_STORM_MIDX + (row << 2));

	reg_bit_set(RTL837X_STORM_CTRL + (type << 2), port);
}


void storm_off(uint8_t port, __xdata uint8_t type) __banked
{
	if (!MACHINE_PORT_VALID(port) || type >= STORM_TYPES)
		return;
	reg_bit_clear(RTL837X_STORM_CTRL + (type << 2), port);
}


void storm_show(void) __banked
{
	uint8_t i, t, idx;

	for (i = MACHINE_MIN_PORT; i <= MACHINE_MAX_PORT; i++) {
		print_string("port ");
		write_char('0' + machine.log_to_phys_port[i]);
		for (t = 0; t < STORM_TYPES; t++) {
			print_string(storm_names[t]);
			if (!reg_bit_test(RTL837X_STORM_CTRL + (t << 2), i)) {
				print_string("off");
				continue;
			}
			idx = STORM_METER(i, t);
			reg_read_m(RTL837X_METER_RATE + (idx << 2));
			print_byte(sfr_data[1]); print_byte(sfr_data[2]); print_byte(sfr_data[3]);
			if (reg_bit_test(RTL837X_METER_MODE + ((idx >> 5) << 2), idx & 0x1f))
				print_string(" pps");
			else
				print_string(" kbps");
		}
		write_char('\n');
	}
}
