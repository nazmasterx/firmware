/* Adapted from DrDoof's priority and queue scheduling implementation
 * in RTLPlayground/firmware PR #617. */
#include <stdint.h>
#include "rtl837x_common.h"
#include "rtl837x_sfr.h"
#include "rtl837x_regs.h"
#include "rtl837x_qos.h"
#include "machine.h"

#pragma codeseg BANK3
#pragma constseg BANK3

extern __code const struct machine machine;
extern __xdata uint8_t sfr_data[4];

/* Byte zero in sfr_data holds register bits 31..24. Compare only the
 * requested field. Never write other fields from a zeroed scratch word. */
static uint8_t qos_field(__xdata uint16_t reg, __xdata uint8_t index,
			 __xdata uint8_t mask, __xdata uint8_t value)
{
	reg_read_m(reg);
	if ((sfr_data[index] & mask) == value)
		return 1;
	sfr_data[index] = (sfr_data[index] & ~mask) | value;
	reg_write_m(reg);
	reg_read_m(reg);
	return (sfr_data[index] & mask) == value;
}

uint8_t qos_dot1q_set(uint8_t on) __banked
{
	if (on > 1)
		return 0;
	return qos_field(RTL837X_PRI_WEIGHT, 3, PRI_WEIGHT_MASK, on ? PRI_WEIGHT_DOT1Q : 0);
}

uint8_t qos_pcp_set(uint8_t pcp, __xdata uint8_t priority) __banked
{
	if (pcp >= QOS_PRIORITIES || priority >= QOS_PRIORITIES)
		return 0;
	if (pcp & 1)
		return qos_field(RTL837X_DOT1Q_PRI_REMAP, 3 - (pcp >> 1), PRI_REMAP_MASK << 4, priority << 4);
	return qos_field(RTL837X_DOT1Q_PRI_REMAP, 3 - (pcp >> 1), PRI_REMAP_MASK, priority);
}

uint8_t qos_queue_set(__xdata uint8_t port, __xdata uint8_t queue, __xdata uint8_t weight) __banked
{
	__xdata uint8_t i;

	if (!MACHINE_PORT_VALID(port) || IS_PHYS_PORT_INVALID(machine.log_to_phys_port[port])
	    || queue >= QOS_QUEUES || !weight || (weight > QOS_WEIGHT_MAX && weight != SCHED_Q_STRICT))
		return 0;
	if (queue == QOS_CTRL_QUEUE && weight != SCHED_Q_STRICT) {
		for (i = 0; i < QOS_CTRL_QUEUE; i++) {
			reg_read_m(QOS_QUEUE_REG(port, i));
			if (sfr_data[3] & SCHED_Q_STRICT)
				return 0;
		}
	} else if (weight == SCHED_Q_STRICT && queue != QOS_CTRL_QUEUE) {
		/* Confirm Q7 protection before enabling any lower strict queue.
		 * Keep it in place if the lower queue fails readback. */
		if (!qos_field(QOS_QUEUE_REG(port, QOS_CTRL_QUEUE), 3, 0xff, SCHED_Q_STRICT))
			return 0;
	}
	return qos_field(QOS_QUEUE_REG(port, queue), 3, 0xff, weight);
}

void qos_show(void) __banked
{
	__xdata uint8_t port, i;

	reg_read_m(RTL837X_PRI_WEIGHT);
	print_string("802.1p priority: ");
	print_string((sfr_data[3] & PRI_WEIGHT_MASK) ? "on\npcp:" : "off\npcp:");

	reg_read_m(RTL837X_DOT1Q_PRI_REMAP);
	for (i = 0; i < QOS_PRIORITIES; i++) {
		write_char(' ');
		write_char('0' + ((sfr_data[3 - (i >> 1)] >> ((i & 1) << 2)) & PRI_REMAP_MASK));
	}

	print_string("\nqueue weights\n");
	for (port = MACHINE_MIN_PORT; port <= MACHINE_MAX_PORT; port++) {
		if (IS_PHYS_PORT_INVALID(machine.log_to_phys_port[port]))
			continue;
		print_string("port ");
		print_phys_port(port);
		for (i = 0; i < QOS_QUEUES; i++) {
			reg_read_m(QOS_QUEUE_REG(port, i));
			write_char(' ');
			if (sfr_data[3] & SCHED_Q_STRICT)
				print_string("sp");
			else
				itoa(sfr_data[3]);
		}
		write_char('\n');
	}
}
