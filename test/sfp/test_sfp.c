/* Exercise the production SFP block reader with the six-port PCB definition.
 * Only the register transfers are simulated. */
#include <assert.h>
#include <stdio.h>
#include "rtl837x_common.h"
#include "rtl837x_sfr.h"
#define POLL_LIMIT 4096u

uint8_t sfp_buf[16];
volatile uint8_t SFR_DATA_24, SFR_DATA_16, SFR_DATA_8, SFR_DATA_0;

static struct {
    unsigned writes, words, polls[2], busy[2];
    uint8_t reg, len;
    bool nack, previous_nack;
} bus;

void reg_write(uint16_t addr)
{
    assert(bus.polls[0] > bus.busy[0] && !bus.words);
    if (bus.writes == 0) {
        assert(addr == 0x0420 && SFR_DATA_0 == (bus.reg & 127));
        assert(!SFR_DATA_24 && !SFR_DATA_16 && !SFR_DATA_8);
    } else {
        /* GPIO39 SDA4, GPIO40 SCL3, slave 0x50 or 0x51, read trigger. */
        assert(bus.writes == 1 && addr == 0x0418);
        assert(!SFR_DATA_24 && SFR_DATA_16 == 0x10 + bus.len - 1);
        assert(SFR_DATA_8 == 0x72 && SFR_DATA_0 == (bus.reg < 128 ? 0x81 : 0x89));
    }
    bus.writes++;
}

static uint8_t value(unsigned byte)
{
    return (uint8_t)((bus.reg + byte) ^ 0x5a);
}

void reg_read(uint16_t addr)
{
    if (addr == 0x0418) {
        assert(bus.writes != 1 && !bus.words);
        unsigned phase = bus.writes == 2;
        assert(bus.polls[phase] < POLL_LIMIT);
        SFR_DATA_0 = ++bus.polls[phase] <= bus.busy[phase] ? 1 :
                     (phase ? bus.nack : bus.previous_nack) ? 2 : 0;
        return;
    }
    assert(bus.writes == 2 && bus.polls[1] > bus.busy[1] && !bus.nack);
    unsigned offset = 4 * bus.words++;
    assert(offset < bus.len && addr == 0x0424 + offset);
    SFR_DATA_0 = value(offset);
    SFR_DATA_8 = value(offset + 1);
    SFR_DATA_16 = value(offset + 2);
    SFR_DATA_24 = value(offset + 3);
}

static void begin(unsigned reg, unsigned len)
{
    memset(&bus, 0, sizeof bus);
    bus.reg = reg;
    bus.len = len;
    memset(sfp_buf, 0xa5, sizeof sfp_buf);
}

static void check_block(unsigned bytes)
{
    for (unsigned i = 0; i < sizeof sfp_buf; i++)
        assert(sfp_buf[i] == (i < bytes ? value(i) : 0xa5));
}

static void good(void)
{
    assert(sfp_read_block(1, bus.reg, bus.len));
    assert(bus.writes == 2 && bus.words == (bus.len + 3u) / 4);
    check_block(bus.len);
}

int main(void)
{
    begin(224, 16);
    assert(!sfp_read_block(0, 224, 16)); /* 10G copper on this PCB */
    assert(!sfp_read_block(2, 224, 16) && !sfp_read_block(255, 224, 16));
    assert(!sfp_read_block(1, 224, 0) && !sfp_read_block(1, 224, 17));
    assert(!sfp_read_block(1, 224, 255) && !bus.writes && !bus.polls[0]);
    check_block(0);

    unsigned valid = 0;
    for (unsigned reg = 0; reg < 256; reg++) {
        for (unsigned len = 1; len <= 16; len++) {
            begin(reg, len);
            if ((reg % 128) + len <= 128) {
                good();
                valid++;
            } else {
                assert(!sfp_read_block(1, reg, len) && !bus.writes && !bus.polls[0]);
                check_block(0);
            }
        }
    }
    assert(valid == 3856);
    puts("PASS 3856 valid blocks, 240 crossing reads rejected, slot checks and byte order");

    begin(224, 16);
    bus.nack = true;
    bus.busy[1] = 3;
    assert(!sfp_read_block(1, 224, 16));
    assert(bus.writes == 2 && bus.polls[1] == 4 && !bus.words);
    check_block(0);
    begin(224, 16);
    bus.previous_nack = true;
    bus.busy[0] = bus.busy[1] = POLL_LIMIT - 1;
    good();
    assert(bus.polls[0] == POLL_LIMIT && bus.polls[1] == POLL_LIMIT);
    for (unsigned phase = 0; phase < 2; phase++) {
        begin(224, 16);
        bus.busy[phase] = POLL_LIMIT;
        assert(!sfp_read_block(1, 224, 16));
        assert(bus.polls[phase] == POLL_LIMIT && !bus.words && bus.writes == 2 * phase);
        check_block(0);
        begin(224, 16);
        good();
    }
    puts("PASS module NACK, both busy limits, last-poll success and next-call recovery");

    return 0;
}
