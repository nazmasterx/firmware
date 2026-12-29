/* Adapted from DrDoof, RTLPlayground/firmware PR #617. */
#ifndef _RTL837X_QOS_H_
#define _RTL837X_QOS_H_

#include <stdint.h>

#define QOS_QUEUES		8
#define QOS_PRIORITIES		8
#define QOS_WEIGHT_MAX		127
#define QOS_CTRL_QUEUE		7
#define QOS_QUEUE_REG(p, q) (RTL837X_SCHED_PORT_Q_CTRL + ((uint16_t)(p) << 10) + ((q) << 2))

uint8_t qos_dot1q_set(uint8_t on) __banked;
uint8_t qos_pcp_set(uint8_t pcp, __xdata uint8_t priority) __banked;
uint8_t qos_queue_set(__xdata uint8_t port, __xdata uint8_t queue, __xdata uint8_t weight) __banked;
void qos_show(void) __banked;

#endif
