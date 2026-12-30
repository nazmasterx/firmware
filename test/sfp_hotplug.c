/* Exercise the board mapping, production SFP poll and real timer with
 * scripted GPIO and module EEPROM. No physical devices are involved. */
#include <assert.h>
#include <stdio.h>
#include "rtl837x_common.h"
#include "rtl837x_phy.h"
#include "rtl837x_serdes.h"
#include "sfp.h"

volatile uint32_t ticks;
static unsigned pins, reads, fail_read, enables, disables;
static bool absent, unplug, replacement;
extern uint8_t sfp_wake_pending[2];

void write_char(char c) { (void)c; }
void print_string(const char *p) { (void)p; }
void print_byte(uint8_t v) { (void)v; }
void print_phys_port(uint8_t v) { (void)v; }

bool gpio_pin_test(uint8_t pin)
{
	assert(pin == 30 || pin == 37);
	++pins;
	return absent;
}

bool sfp_read_block(uint8_t slot, uint8_t reg, uint8_t len)
{
	assert(slot == 1 && len && len <= 16);
	if (++reads == fail_read) return false;
	memset(sfp_buf, replacement ? 'B' : 'A', len);
	if (reg == 11) sfp_buf[1] = replacement ? 0x0d : 0x67;
	if (reg == 92) sfp_buf[0] = replacement ? 0 : 0x40;
	if (reg == 68 && unplug) absent = true;
	return true;
}

void sds_pcs_config(uint8_t slot, enum sds_modes mode, bool inband)
{
	assert(slot == 1);
	if (inband) {
		assert(!absent && mode == (replacement ? SDS_1000BASEX : SDS_10GBASER));
		++enables;
	} else {
		assert(mode == SDS_OFF);
		++disables;
	}
}

static void empty(void)
{
	assert(!sfp_options[1] && !sfp_quirks[1]);
	assert(!sfp_module_vendor[1][0] && !sfp_module_model[1][0] && !sfp_module_serial[1][0]);
}

static void insert(void)
{
	absent = false;
	reads = 0;
	handle_sfp();
	empty();
	assert(sfp_wake_pending[1] && !reads);
	ticks += SFP_WAKE_TICKS - 1;
	handle_sfp();
	assert(!reads);
	++ticks;
	handle_sfp();
}

int main(void)
{
	sfp_pins_last = 0x33;
	ticks = UINT32_MAX - 20;
	sfp_speed[1] = SFP_SPEED_AUTO;
	absent = true;
	insert();
	assert(enables == 1 && reads == 8 && sfp_options[1] == 0x40);
	assert(sfp_module_vendor[1][0] == 'A');
	pins = reads = 0;
	for (unsigned i = 0; i < 10000; ++i) handle_sfp();
	assert(!reads && pins == 20000 && enables == 1);
	printf("Stable module: %u GPIO samples, %u EEPROM reads for 10000 polls\n", pins, reads);
	absent = true;
	handle_sfp();
	assert(disables == 1);
	empty();
	replacement = true;
	for (fail_read = 1; fail_read <= 8; ++fail_read) {
		insert();
		assert(enables == 1 && reads == fail_read);
		empty();
	}
	fail_read = 0;
	unplug = true;
	insert();
	assert(absent && enables == 1);
	empty();
	unplug = false;
	insert();
	assert(enables == 2 && reads == 8 && !sfp_options[1]);
	assert(sfp_module_vendor[1][0] == 'B' && sfp_module_model[1][0] == 'B' && sfp_module_serial[1][0] == 'B');
	absent = true;
	handle_sfp();
	absent = false;
	handle_sfp();
	assert(sfp_wake_pending[1]);
	absent = true;
	handle_sfp();
	assert(!sfp_wake_pending[1] && enables == 2);
	empty();
	puts("PASS SFP removal, wake cancellation, clock wrap, eight read faults, mid-probe unplug and replacement");
	return 0;
}
