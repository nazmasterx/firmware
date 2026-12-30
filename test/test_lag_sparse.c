#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "rtl837x_common.h"
#include "rtl837x_port.h"
#include "machine.h"
#include "page_impl.h"
#include <test/support.h>
#include <test/hw_mock.h>

extern uint8_t outbuf[TCP_OUTBUF_SIZE];
extern uint16_t slen;

int main(void)
{
	hw_reset();
	out_reset();
	port_pvid_set(4, 10);
	port_pvid_set(7, 20);
	CHECK(send_lag_check(0x109), "reject mask with an unmapped port");
	CHECK(!send_lag_check(0x09), "two valid front-panel ports");
	CHECK(slen < TCP_OUTBUF_SIZE, "response fits output buffer");
	outbuf[slen < TCP_OUTBUF_SIZE ? slen : TCP_OUTBUF_SIZE - 1] = 0;
	CHECK(strstr((char *)outbuf, "\"port\":1,\"pvid\":10"), "physical port one maps to logical four");
	CHECK(strstr((char *)outbuf, "\"port\":4,\"pvid\":20"), "physical port four maps to logical seven");
	CHECK(!strstr((char *)outbuf, "\"port\":255"), "unused logical ports omitted");
	printf("LAG sparse mapping: %d checks, %d failed\n", tests_run, tests_failed);
	return tests_failed ? 1 : 0;
}
