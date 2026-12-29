#ifndef MGMT_TRIAL_H
#define MGMT_TRIAL_H

#include <stdint.h>

extern __xdata uint16_t trial_id;
void trial_begin(void) __banked;
uint8_t trial_record_vlan(uint16_t vid) __banked;
void trial_revert(void) __banked;
void trial_poll(void) __banked;

/* Restore the pre-edit table word and individual PVIDs, even where a
 * trunk had different PVIDs before the edit. */
void trial_write_vlan(uint16_t vid, __xdata uint8_t *word) __banked;
void trial_write_pvid(uint8_t port, __xdata uint16_t vid) __banked;

#endif
