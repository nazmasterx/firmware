/*
 * test_page_json.c - the JSON generators of httpd/page_impl.c, fed by the
 * table code of rtl837x_port.c over the simulated engine. Both modules are
 * compiled unmodified, so what the web page shows is checked against what
 * the CLI configured, through the same bytes the switch would hold.
 */
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

#include "rtl837x_common.h"
#include "rtl837x_regs.h"
#include "rtl837x_port.h"
#include "machine.h"
#include "phy.h"
#include "sfp.h"
#include "rtl837x_sfr.h"
#include "page_impl.h"
#include <test/support.h>
#include <test/hw_mock.h>

extern uint8_t  outbuf[TCP_OUTBUF_SIZE];
extern uint16_t slen;
extern uint8_t  vlan_names[VLAN_NAMES_SIZE];
extern uint16_t vlan_ptr;
extern uint16_t management_vlan;

/* The response body: what follows the blank line after the header. */
static const char *body(void)
{
	outbuf[slen < TCP_OUTBUF_SIZE ? slen : TCP_OUTBUF_SIZE - 1] = 0;
	const char *p = strstr((const char *)outbuf, "\r\n\r\n");
	return p ? p + 4 : (const char *)outbuf;
}

static int has(const char *needle) { return strstr(body(), needle) != 0; }

static int count(const char *needle)
{
	int n = 0;
	for (const char *p = body(); (p = strstr(p, needle)); p += strlen(needle))
		n++;
	return n;
}

/* Brackets and braces balance outside strings, quotes pair up. */
static int balanced(void)
{
	int depth = 0, instr = 0;
	for (const char *p = body(); *p; p++) {
		if (*p == '"') { instr = !instr; continue; }
		if (instr) continue;
		if (*p == '{' || *p == '[') depth++;
		if (*p == '}' || *p == ']') depth--;
		if (depth < 0) return 0;
	}
	return depth == 0 && !instr;
}

static void name_vlan(uint16_t vid, const char *name)
{
	static const char h[] = "0123456789abcdef";
	vlan_names[vlan_ptr++] = h[(vid >> 8) & 0xf];
	vlan_names[vlan_ptr++] = h[(vid >> 4) & 0xf];
	vlan_names[vlan_ptr++] = h[vid & 0xf];
	while (*name) vlan_names[vlan_ptr++] = *name++;
	vlan_names[vlan_ptr++] = ' ';
	vlan_names[vlan_ptr] = 0;
}

static void make_vlan(uint16_t vid, uint16_t members, uint16_t tagged)
{
	vlan_settings.vlan = vid;
	vlan_settings.members = members;
	vlan_settings.tagged = tagged;
	vlan_create();
}

static void t_history(void)
{
	extern uint8_t cmd_history[CMD_HISTORY_SIZE];
	extern uint16_t cmd_history_ptr, cmd_history_revision;
	memset(cmd_history, 0, CMD_HISTORY_SIZE);
	cmd_history_ptr = 0;
	cmd_history_revision = 12345;
	send_cmd_log();
	CHECK(!*body() && strstr((char *)outbuf, "X-Log-Revision: 12345\r\n"), "empty log with revision");
	memset(cmd_history, 'x', CMD_HISTORY_SIZE - 1);
	cmd_history[CMD_HISTORY_SIZE - 2] = '\n';
	cmd_history_ptr = CMD_HISTORY_SIZE - 1;
	send_cmd_log();
	CHECK(strlen(body()) == CMD_HISTORY_SIZE - 1 && strstr((char *)outbuf, "X-Log-Full: 0"),
	      "last byte free retains the first line");
	cmd_history[CMD_HISTORY_SIZE - 1] = '\n';
	cmd_history_ptr = 0;
	memcpy(cmd_history, "tail\nport 2 on\n", 15);
	send_cmd_log();
	CHECK(strstr(body(), "port 2 on\n") && !has("tail") && strstr((char *)outbuf, "X-Log-Full: 1"),
	      "wrapped ring reports lost history and omits the partial line");
	memset(cmd_history, 0, CMD_HISTORY_SIZE);
}

static void t_vlan(void)
{
	printf("[test] /vlan.json shows what vlan_create and pvid wrote\n");
	hw_reset(); out_reset(); vlan_ptr = 0; vlan_names[0] = 0;
	make_vlan(10, 0x0015, 0x0004);
	name_vlan(10, "lab");
	port_pvid_set(0, 10);
	port_pvid_set(2, 10);
	port_pvid_set(4, 20);
	send_vlan(10);
	char want[32];
	snprintf(want, sizeof want, "\"untagged_members\":[");
	CHECK(has(want), "untagged_members is the entry word");
	CHECK(has("\"name\":\"lab\""), "name comes from the name table");
	CHECK(has("\"pvid\":[1,3]"), "pvid array has ports 1 and 3, not 5");
	CHECK(balanced(), "valid JSON");
}

static void t_lag_check(void)
{
	printf("[test] LAG policy uses physical port masks and full VLAN range\n");
	hw_reset(); out_reset();
	make_vlan(1, 0x7, 0);
	make_vlan(4094, 0x6, 0x4);
	port_pvid_set(1, 22);
	port_pvid_set(2, 1);
	send_lag_check(0x6);
	CHECK(balanced() && count("\"port\":") == 2 && has("\"vid\":4094"), "last VID, selected ports only");
	CHECK(has("\"port\":2,\"pvid\":22") && has("\"port\":3,\"pvid\":1"), "different PVIDs");
	CHECK(has("\"tag\":\"T\"") && has("\"tag\":\"U\""), "tagged vs untagged");
	make_vlan(22, 0x2, 0);
	send_lag_check(0x6);
	CHECK(has("\"vid\":22") && has("\"tag\":\"-\""), "first difference includes nonmember");
	make_vlan(22, 0x6, 0);
	make_vlan(4094, 0x6, 0x6);
	send_lag_check(0x6);
	CHECK(has("\"vid\":0") && balanced(), "matching memberships");
}

static void t_vlanlist(void)
{
	printf("[test] /vlanlist.json lists the VLANs that exist\n");
	hw_reset(); out_reset(); vlan_ptr = 0; vlan_names[0] = 0;
	make_vlan(10, 0x0015, 0x0004);
	make_vlan(20, 0x00f0, 0x0000);
	make_vlan(4094, 0x0001, 0x0000);
	name_vlan(10, "lab");
	name_vlan(4094, "top");
	management_vlan = 10;
	send_vlanlist();
	CHECK(has("\"mgmt\":10"), "management VLAN");
	CHECK(has("{\"id\":10,\"name\":\"lab\"}"), "VLAN 10 with its name");
	CHECK(has("{\"id\":20,\"name\":\"\"}"), "VLAN 20 without a name");
	CHECK(has("{\"id\":4094,\"name\":\"top\"}"), "VLAN 4094 is the last one listed");
	CHECK(count("\"id\":") == 3, "and nothing else");
	CHECK(balanced(), "valid JSON");
	vlan_delete(20);
	send_vlanlist();
	CHECK(count("\"id\":") == 2 && !has("\"id\":20"), "a deleted VLAN drops out");
	management_vlan = 1;
}

static const uint8_t base_mac[6] = { 0x00, 0x11, 0x22, 0x33, 0x44, 0x00 };

static void put(uint16_t idx, uint8_t last, uint16_t vid, uint8_t logicalport, bool st)
{
	uint8_t m[6];
	memcpy(m, base_mac, 6);
	m[5] = last;
	hw_l2_put(idx, m, vid, logicalport, st);
}

static void t_l2(void)
{
	printf("[test] /l2.json walks the table\n");
	hw_reset(); out_reset();
	put(0x010, 0x01, 1, 4, false);
	put(0x020, 0x02, 2, CPU_LOGICAL_PORT, true);
	put(0x8f0, 0x03, 1, 7, false);
	hw_reg_set(RTL837x_TBL_DATA_0, 1u << 18);
	send_l2(0);
	CHECK(count("\"mac\":") == 4, "three entries, and the first one again: that repeat is how the page sees the wrap");
	CHECK(count("\"idx\":\"0010\"") == 2 && strstr(body(), "\"idx\":\"0010\"}]"), "the repeat closes the list");
	CHECK(has("{\"vlan\":\"001\",\"mac\":\"00:11:22:33:44:01\",\"type\":\"l\",\"port\":5,\"lag\":0,\"idx\":\"0010\"}"), "learned entry, VLAN, port and index");
	CHECK(has("\"mac\":\"00:11:22:33:44:02\",\"type\":\"s\",\"port\":0"), "static entry on the CPU port");
	CHECK(has("\"idx\":\"08f0\""), "an index above 0x800 keeps its high bit");
	CHECK(balanced(), "valid JSON");

	out_reset();
	send_l2(0x100);
	const char *b = body();
	CHECK(strstr(b, "44:03") && strstr(b, "44:03") < strstr(b, "44:01"), "starting at 0x100 lists 0x8f0 first and wraps");
	CHECK(count("\"mac\":") == 4 && count("44:03") == 2, "and still finds all three before repeating 0x8f0");
}

/* Walk the table the way the page does: ask for the index after the last
 * entry of each page until an index comes back that was seen before. */
static void t_l2_page(void)
{
	printf("[test] /l2.json pages the way the web page walks it\n");
	hw_reset(); out_reset();
	for (int i = 0; i < 40; i++)
		put(0x100 + i * 3, 0x10 + i, 1, i % 8, false);
	uint8_t seen[4096 / 8] = { 0 };
	int pages = 0, unique = 0, wrapped = 0, idx = 0, biggest = 0;
	while (!wrapped && pages < 10) {
		out_reset();
		send_l2(idx);
		pages++;
		if (slen > TCP_OUTBUF_SIZE || !balanced())
			break;
		if ((int)slen > biggest)
			biggest = slen;
		int n = 0, last = -1;
		for (const char *p = body(); (p = strstr(p, "\"idx\":\"")); p += 7) {
			int v = (int)strtol(p + 7, 0, 16);
			n++;
			if (seen[v >> 3] & (1 << (v & 7))) { wrapped = 1; break; }
			seen[v >> 3] |= 1 << (v & 7);
			unique++;
			last = v;
		}
		if (!n)
			break;
		idx = last + 1;
	}
	CHECK(wrapped, "the walk ends on a repeated index");
	CHECK(unique == 40, "and has visited every entry once");
	CHECK(pages == 2, "in two pages");
	CHECK(biggest <= TCP_OUTBUF_SIZE, "no page outgrows outbuf");
	CHECK(balanced(), "every page is valid JSON");
}

extern uint8_t flash_image[CONFIG_LEN];
extern uint32_t flash_bytes_read;

static void t_config(void)
{
	char cfg[301];

	printf("[test] /config reads the flash a chunk at a time\n");
	for (int i = 0; i < 300; i++)
		cfg[i] = (i % 20 == 19) ? '\n' : 'a' + i % 20;
	cfg[300] = 0;
	memset(flash_image, 0, sizeof(flash_image));
	memcpy(flash_image, cfg, 300);
	hw_reset(); out_reset();
	flash_bytes_read = 0;
	send_config();
	printf("      %u bytes read from the flash\n", (unsigned)flash_bytes_read);
	CHECK(!strcmp(body(), cfg), "the configuration is sent up to its NUL");
	CHECK(flash_bytes_read <= 2 * 256 + 300, "two chunks are scanned for the NUL, then the text is read");
}

/* A storm page covers four traffic classes. Two mode registers meet at
 * meters 31/32. Compare every field, including disabled meters and port 8. */
static void t_storm(void)
{
	extern const struct machine machine;
	static const char *const names[] = {"bcast", "mcast", "ucast", "umcast"};
	const unsigned ports = MACHINE_MAX_PORT - MACHINE_MIN_PORT + 1;
	const unsigned reads = 4 + (MACHINE_MIN_PORT < 2 ? 2 : 1) + 4 * ports;
	char expected[TCP_OUTBUF_SIZE];

	hw_reset();
	for (unsigned pass = 0; pass < 2; pass++) {
		uint32_t modes[2] = {0x96000000, 0x0a35d27c};
		uint16_t active[4] = {0x101, 0x052, 0x0a4, 0x1c8};
		for (unsigned t = 0; t < 4; t++) {
			if (pass) active[t] ^= 0x1ff;
			hw_reg_set(RTL837X_STORM_CTRL + 4*t, active[t]);
		}
		for (unsigned w = 0; w < 2; w++) {
			if (pass) modes[w] = ~modes[w];
			hw_reg_set(RTL837X_METER_MODE + 4*w, modes[w]);
		}
		char *p = expected;
		*p++ = '[';
		for (unsigned i = MACHINE_MIN_PORT; i <= MACHINE_MAX_PORT; i++) {
			if (i != MACHINE_MIN_PORT) *p++ = ',';
			p += sprintf(p, "{\"port\":%u", (unsigned)machine.log_to_phys_port[i]);
			for (unsigned t = 0; t < 4; t++) {
				unsigned m = 24 + 4*i + t;
				unsigned rate = (pass ? 0xabc000 : 0x001200) + m;
				hw_reg_set(RTL837X_METER_RATE + 4*m, 0xfe000000u | rate);
				p += sprintf(p, ",\"%s\":{\"enabled\":%s,\"unit\":\"%s\",\"rate\":\"0x%06x\"}",
					names[t], (active[t] >> i) & 1 ? "true" : "false",
					(modes[m / 32] >> (m % 32)) & 1 ? "pps" : "kbit/s", rate);
			}
			*p++ = '}';
		}
		strcpy(p, "]");
		unsigned long start = hw_reads;
		send_storm();
		printf("storm: %u ports, %lu reads, %lu writes\n", ports, hw_reads - start, hw_writes);
		CHECK(!strcmp(body(), expected), "fresh storm JSON, including port order and meter units");
		CHECK(hw_reads - start == reads && !hw_writes, "one read per storm register, no writes");
	}
}

static void t_status_macs(void)
{
	const char *p1, *end, *mac;

	printf("[test] /status.json reports the MAC addresses learned on each port\n");
	hw_reset(); out_reset();
	hw_reg_set(RTL837X_L2_LRN_PORT_CONSTRT_CNT + (1 << 2), 0x21);
	send_traffic();
	p1 = strstr(body(), "\"port\":2,");
	end = p1 ? strchr(p1, '}') : NULL;
	mac = p1 ? strstr(p1, "\"macs\":\"0x21\"") : NULL;
	CHECK(mac && mac < end, "port 1 shows its learned count");
	CHECK(has("\"macs\":\"0x0\""), "a port without learned addresses shows 0");
	CHECK(slen <= TCP_OUTBUF_SIZE, "fits the buffer");
	CHECK(balanced(), "valid JSON");
}

static void t_status_counters(void)
{
	printf("[test] /status.json prints 64-bit packet counters in full\n");
	hw_reset(); out_reset();
	hw_counter_set(0, STAT_COUNTER_TX_PKTS, 0x100000005ULL);
	hw_counter_set(0, STAT_COUNTER_RX_PKTS, 0x00000000000000ffULL);
	hw_counter_set(1, STAT_COUNTER_TX_PKTS, 0x00000001ffffffffULL);
	send_traffic();
	CHECK(has("\"txG\":\"0x100000005\""), "a counter past 2^32 keeps the zeros of its low word");
	CHECK(has("\"rxG\":\"0xff\""), "a small counter stays short");
	CHECK(has("\"txG\":\"0x1ffffffff\""), "a low word of all ones");
	out_reset();
	send_counters(1);
	CHECK(has("\"0x100000005\"") && has("\"0x0\""), "/counters.json prints them the same way");
	CHECK(slen <= TCP_OUTBUF_SIZE, "fits the buffer");
	CHECK(balanced(), "valid JSON");
}

/* Give every copper port the same MMD 7.32 value so that a set bit alone
 * cannot turn an internal 2.5G PHY into a 10G port. */
static uint16_t mgbase, power;
void phy_read(uint8_t phy_id, uint8_t dev_id, uint16_t reg)
{
	uint16_t v = 0;
	if (dev_id == PHY_MMD_AN && reg == PHY_ANEG_MGBASE_CTRL) v = mgbase;
	if (dev_id == PHY_MMD31 && reg == 0xa610 && phy_id == MAC_SDS0) v = power;
	SFR_DATA_U16 = v;
	SFR_DATA_8 = v >> 8;
	SFR_DATA_0 = v;
}

static void t_ports(void)
{
	hw_reset(); out_reset();
	mgbase = 0x7181;
	power = 0x2040;
	sfp_pins_last = 0xff;
	sfp_speed[1] = SFP_SPEED_10G;
	send_ports();
	CHECK(balanced() && count("\"port\":") == 9, "all nine ports fit");
	CHECK(count("\"copper10G\":true") == 1, "only the external PHY supports 10G");
	CHECK(count("\"adv\":[\"10G\",\"5G\",\"2.5G\"]") == 1, "10G, 5G and 2.5G advertised");
	CHECK(count("\"adv\":[\"2.5G\"]") == 7, "internal PHY rates unchanged");
	CHECK(has("\"sfpMode\":5,\"enabled\":false"), "the SFP rate survives an empty cage");
	CHECK(count("\"enabled\":true") == 8, "unrelated control bits leave copper enabled");

	mgbase = 0x6101;
	power |= 0x0800;
	sfp_speed[1] = SFP_SPEED_AUTO;
	send_ports();
	CHECK(has("\"enabled\":false,\"adv\":[\"5G\"]"), "power down preserves 5G advertisement");
	CHECK(has("\"sfpMode\":0"), "SFP auto is reported explicitly");
	mgbase = 0x7001;
	power = 0;
	send_ports();
	CHECK(has("\"enabled\":true,\"adv\":[\"10G\"]"), "10G only");
}

int main(void)
{
	printf("== httpd/page_impl.c JSON tests ==\n");
	t_history();
	t_vlan();
	t_lag_check();
	t_vlanlist();
	t_l2();
	t_l2_page();
	t_status_counters();
	t_storm();
	t_status_macs();
	t_config();
	t_ports();
	printf("\n%d checks, %d failed\n", tests_run, tests_failed);
	return tests_failed ? 1 : 0;
}
