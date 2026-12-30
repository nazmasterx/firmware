// Run with node test/test_config_order.js. Use the production merge function.
const assert = require("node:assert/strict");
const path = require("node:path");
const file = process.argv[2] || path.join(__dirname, "../html/app.js");

// Load the whole dashboard with inert DOM and network hooks. Exercise the same
// command rules and merge function as Save, including in minified builds.
const element = {
    addEventListener() {}, appendChild() {}, setAttribute() {},
    classList: { toggle() {}, remove() {}, add() {} }, querySelectorAll: () => [],
    tBodies: [{ rows: [] }]
};
const ctx = {
    document: {
        hidden: true, documentElement: { dataset: {} },
        getElementById: () => element, createElement: () => element, querySelectorAll: () => []
    },
    navigator: { language: "en" }, location: { hash: "#dash" },
    matchMedia: () => element, addEventListener() {}, setTimeout() {},
    fetch: () => new Promise(() => {})
};
ctx.window = ctx;
require("node:vm").runInNewContext(require("node:fs").readFileSync(file, "utf8"), ctx);

let count = 0;
function check(base, log, expected) {
    const input = base.slice();
    const saved = Array.from(ctx.mergeConf(input, [log]));
    assert.deepEqual(saved, expected);
    assert.deepEqual(input, base);
    assert.deepEqual(Array.from(ctx.mergeConf(saved, [""])), saved);
    count++;
}

const dhcp = "ip dhcp", host = "hostname Relay", vlan = "vlan 7 2t", port = "port 2 name Desk";
check(["hostname old", dhcp, vlan], host, [host, dhcp, vlan]);
check([vlan, dhcp, port], "hostname old\r\n" + host, [vlan, host, dhcp, port]);
check([dhcp, vlan, host], port, [host, dhcp, vlan, port]);
check([host, vlan, dhcp], port, [host, vlan, dhcp, port]);
check([], dhcp + "\n" + host, [host, dhcp]);
check([host, "ip 192.0.2.2", "gw 192.0.2.1", "dns server 192.0.2.3"], dhcp, [host, dhcp]);
check([dhcp, vlan], "ip 192.0.2.2\n" + host, [vlan, "ip 192.0.2.2", host]);
check([dhcp], port, [dhcp, port]);
check([vlan], host, [vlan, host]);
// Leave ambiguous hand-written sequences and unknown commands alone.
for (const base of [[dhcp, "hostname one", host], [dhcp, "ip 192.0.2.2", host],
                    [dhcp, dhcp, host], [dhcp, "ip", host], [dhcp, "hostname", host],
                    [dhcp, "hostname too many words"], [dhcp, "hostname " + "a".repeat(24)],
                    [dhcp, "# hostname Relay"]])
    check(base, "", base);
console.log("PASS", count, "configuration order cases including repeat saves");
