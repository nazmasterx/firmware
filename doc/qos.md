# Traffic priority and egress queues

Adapted from DrDoof's [priority and queue scheduling work](https://github.com/RTLPlayground/firmware/pull/617)
at 8ef139cb6fceeeedff8490964e2a8fd3c3cd8263. The register definitions are experimental on RTL8372.
A successful readback confirms the field value. Test service order under congestion on your board.

Leave existing settings in place unless traffic competes for a busy output. Priority cannot add link capacity.
Before changing anything, run `qos` and record the existing values. A reset value of zero is displayed
as observed. The editor only accepts weights from 1 to 127, so it cannot restore every possible raw
reset value. Test on an isolated switch with a working recovery path.

## Commands

| Command | Effect |
| --- | --- |
| `qos` | Read the VLAN source, tag map and eight queue values per front port without changing them. |
| `qos on` | Give VLAN tag priority (802.1p) a source weight of 1 in the first classifier table. Only trust markings from devices you control. |
| `qos off` | Set that source weight to zero. The tag map, scheduler and CPU priority requests stay in place. |
| `qos pcp 5 6` | Map priority code point 5 from a tagged frame to internal priority 6. Each value must be 0–7. |
| `qos queue 1 2 3` | Give output port 1, queue 2 a relative weight of 3. This affects service when queues compete. |
| `qos queue 1 5 sp` | Select strict service on port 1, queue 5. Earlier service can starve other traffic. This also selects strict service on queue 7. |

Queue numbers start at 0. The port number is the front label. The driver translates it to a logical
MAC and rejects invalid ports, malformed input and out-of-range weights. All three setters return
1 when the requested field matches and 0 on rejection or failed confirmation.

The switch requests priority 7 in the CPU tag for its own LACP, spanning tree and LLDP frames.
Transit frames keep their existing handling. This assumes the priority-to-queue map sends priority
7 to queue 7. The driver confirms strict service on queue 7 before enabling a lower strict queue.
If the second operation fails, check both queues. Queue 7 can remain strict. Restore all lower
queues to weighted service first, then restore queue 7 separately. A refused change does not
automatically undo earlier commands.

The web Save action records changes accepted through the web command path. It also records
implicit promotion of queue 7 when a lower strict queue is later reweighted. Review the resulting
startup commands before saving. Serial-only changes do not go through that web command history.

## Register coverage

| Address | Field |
| --- | --- |
| `0x5198` | VLAN source weight in bits 4–0. Other sources keep their weights. |
| `0x5174` | Internal priority in the low three bits of each four-bit PCP entry. |
| `0x1d28 + 1024 * logical_port + 4 * queue` | Scheduler weight in bits 6–0. Bit 7 selects strict service. |

No classifier or scheduler fields are initialised by this feature at boot unless configured.
Check the source selector at `0x51a0`, the second weight table at `0x519c`, the mapping at
`0x51a4 + 4 * logical_port` and the scheduler selection at `0x4534` on real hardware.
These remain unchanged. This feature does not configure DSCP, rate shaping, remarking, buffer
allocation or IP routing. See [bandwidth limits](bandwidth.md) and [CPU tags](CpuPort.md).

## Verification

Run `make -C test` for the register model and `node test/qos_replay.js` for Save and restart histories.
On a bench, compare ingress traffic with two different PCP values directed to one congested egress.
Measure per-flow throughput, loss and latency with the source disabled and enabled, then change
one weight at a time. Verify control traffic and management reachability during a strict queue test.
Restore the recorded settings and check them again after reboot.
