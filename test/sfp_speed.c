/* Run the production speed command with a fixed port 5 selection. The
 * command parser's token helpers, presence GPIO and EEPROM are fixtures. */
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include "rtl837x_common.h"
#include "rtl837x_phy.h"
#include "rtl837x_serdes.h"
#include "rtl837x_pins.h"
#include "machine.h"
#include "sfp.h"

extern const struct machine machine;
extern uint8_t sfp_wake_pending[2];
volatile uint32_t ticks;
static bool absent;
static unsigned blocks, enabled, disabled;
static const char *speed;
static const uint8_t cmd_words_len = 3, atoi_results_u8 = MAC_SDS1;
#define cmd_parse_port_separator(arg) 1
#define port_to_sds(port) ((port) == MAC_SDS1 ? 1 : -1)
#define cmd_compare(pos, text) (strcmp(speed, (text)) == 0)
#define cmd_error(text) abort()
#define sfp_print_measurements(slot) false
#include "speed_command.inc"

void write_char(char c) { (void)c; }
void print_string(const char *p) { (void)p; }
void print_byte(uint8_t v) { (void)v; }
void print_phys_port(uint8_t v) { (void)v; }

bool gpio_pin_test(uint8_t pin)
{
	assert(pin == 30 || pin == 37);
	return absent;
}

bool sfp_read_block(uint8_t slot, uint8_t reg, uint8_t len)
{
	assert(slot == 1 && len && len <= 16);
	blocks++;
	memset(sfp_buf, 'A', len);
	if (reg == 11) sfp_buf[1] = 0x67;
	return true;
}

void sds_pcs_config(uint8_t slot, enum sds_modes mode, bool inband)
{
	assert(slot == 1);
	if (inband) {
		assert(!absent && mode == SDS_1000BASEX);
		enabled++;
	} else {
		assert(mode == SDS_OFF);
		disabled++;
	}
}

int main(void)
{
	sfp_pins_last = 0x33;
	ticks = UINT32_MAX - 40;
	speed = "1g";
	parse_sfp();
	assert(sfp_wake_pending[1] && !blocks);
	ticks += SFP_WAKE_TICKS;
	handle_sfp();
	assert(enabled == 1 && blocks == 8);

	/* Module disappears after the last poll, before the speed command. */
	absent = true;
	speed = "10g";
	parse_sfp();
	if (disabled != 1) {
		puts("FAIL speed command missed physical removal");
		return 1;
	}
	assert(!sfp_wake_pending[1] && blocks == 8 && (sfp_pins_last & 16));
	parse_sfp();
	assert(disabled == 1 && !sfp_wake_pending[1]);

	absent = false;
	handle_sfp();
	speed = "1g";
	parse_sfp();
	ticks += SFP_WAKE_TICKS - 1;
	handle_sfp();
	assert(blocks == 8);
	++ticks;
	handle_sfp();
	assert(enabled == 2 && blocks == 16);
	parse_sfp();
	assert(sfp_wake_pending[1] && !(sfp_pins_last & 16));
	ticks += SFP_WAKE_TICKS;
	handle_sfp();
	assert(enabled == 3 && blocks == 24 && disabled == 1);
	puts("PASS speed command preserves unplug, single PCS shutdown and delayed re-probe");
	return 0;
}
