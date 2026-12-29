# Check aggregation members

Use **Check members** on a proposed or existing static or LACP group.
Apply repeats the check. A warning can be cancelled without writing any
commands. Check again after changing VLANs, isolation or ingress settings.

The authenticated read-only endpoint `/lagcheck.json?mask=6` selects
front-panel ports 2 and 3. Bit zero selects port 1. The reply includes
the PVID, ingress frame mode, VLAN filtering, external isolation mask
(internal logical bits including the CPU), and link speed per port.
The first differing VLAN is reported as `vid` with U, T or - per member.
Zero means all valid membership and egress tagging entries match.
The UI compares speed only on live links, and duplex only where the
copper PHY reports a supported mode. Disconnected members remain usable.

This is an on-demand preflight. CLI, API and startup commands are unchanged.
