/* Exercise report and leave control egress for one group across 40 VIDs.
 * This is router-cache capacity, not the ASIC multicast table capacity. */
#define main original_suite
#include "test/test_igmp.c"
#undef main

int main(void)
{
	struct wire_out *out = (struct wire_out *)&uip_buf[RTL_FRAME_DESC_SIZE];
	machine_detected.isRTL8373 = false;
	stp_enabled = false;
	link_up = PMASK_6;
	for (unsigned mixed = 0; mixed < 2; mixed++) {
		igmp_enable();
		for (unsigned vid = 100; vid < 140; vid++) {
			unsigned router = mixed ? 5 + (vid + (vid - 100) / 16) % 4 : 6;
			build_tagged(router, vid, all_hosts, IGMP_QUERY, none);
			CHECK(igmp_packet_handler() && uip_len, "query");
			CHECK(out->rtl_tag.pmask == HTONS(PMASK_6 & ~PORT_BIT(router)), "query mask");
		}
		for (unsigned vid = 100; vid < 140; vid++) {
			unsigned router = mixed ? 5 + (vid + (vid - 100) / 16) % 4 : 6;
			uint16_t want = vid < 124 ? PMASK_6 & ~PORT_BIT(4) : PORT_BIT(router);
			for (unsigned leave = 0; leave < 2; leave++) {
				build_tagged(4, vid, grp, leave ? IGMP_V2_LEAVE : IGMP_V2_REPORT, grp);
				CHECK(igmp_packet_handler() && uip_len, "control packet");
				CHECK(out->rtl_tag.pmask == HTONS(want), "wrong VLAN querier or fallback");
				CHECK(out->vlan_tag.vlan == HTONS(vid), "wrong VID");
			}
		}
	}
	printf("40 VIDs, shared and mixed routers, 80 queries, 160 report/leave masks, %d failures\n", fails);
	return !!fails;
}
