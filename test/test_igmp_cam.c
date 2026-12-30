/* Reuse the normal IGMP packet fixture. Supply a lookup hit with a
 * single listener and capture the actual address issued on its leave. */
#define main original_suite
#define reg_read_m fixture_read
#define reg_write fixture_write
#include "test_igmp.c"
#undef reg_write
#undef reg_read_m
#undef main

static unsigned lookup, cleared, writes;
void reg_read_m(uint16_t reg)
{
	fixture_read(reg);
	if (reg == RTL837x_TBL_DATA_0) {
		sfr_data[2] = 0x10 | ((lookup & 0x1000) >> 7) | ((lookup >> 8) & 15);
		sfr_data[3] = lookup;
	}
	if (reg == RTL837x_L2_DATA_OUT_C)
		sfr_data[3] = PORT_BIT(4) >> 2;
}
void reg_write(uint16_t reg)
{
	fixture_write(reg);
	if (reg == RTL837X_TBL_CTRL && (SFR_DATA_0 & TBL_WRITE)) {
		cleared = ((unsigned)SFR_DATA_24 << 8) | SFR_DATA_16;
		writes++;
	}
}

int main(void)
{
	stp_enabled = false;
	igmp_enable();
	for (lookup = 1; lookup < 4160; ++lookup) {
		writes = 0;
		build_tagged(4, 20, all_hosts, IGMP_V2_LEAVE, grp);
		if (!igmp_packet_handler() || writes != 1 || cleared != lookup) {
			printf("FAIL lookup %u issued %u writes to %u\n", lookup, writes, cleared);
			return 1;
		}
	}
	puts("PASS last listener removed at 4095 nonzero SRAM and 64 CAM addresses");
	return 0;
}
