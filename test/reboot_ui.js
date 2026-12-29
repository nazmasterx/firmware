/* Run with node test/reboot_ui.js. Exercise the shipped reboot handler. */
"use strict";
const assert = require("node:assert/strict");
const fs = require("node:fs");
const vm = require("node:vm");
const app = fs.readFileSync(__dirname + "/../html/app.js", "utf8");
const start = app.indexOf('$("sy-reboot").addEventListener');
assert(start > 0);
const src = app.slice(start, app.indexOf("\n});", start) + 4);

async function scenario(trial, response, expected) {
    let click, confirm, settle, calls = 0;
    const state = {info: {trial: trial === "open" ? 7 : 0}};
    const button = {disabled: false, addEventListener: (_, fn) => { click = fn; }};
    const messages = [];
    vm.runInNewContext(src, {
        $: () => button, S: state, t: k => k,
        toast: (k, type) => messages.push([k, type]),
        confirmModal: (_, __, fn) => {confirm = fn;},
        api: (url, opts) => {
            assert.equal(url, "/reset");
            assert.equal(opts.cache, "no-store");
            calls++;
            return new Promise((resolve, reject) => {
                settle = () => response ? resolve(response) : reject(Error("offline"));
            });
        }
    });
    click.call(button);
    if (trial === "open") assert.equal(confirm, undefined);
    else {
        if (trial === "late") state.info.trial = 8;
        confirm();
    }
    if (trial) assert.equal(calls, 0);
    else {
        confirm();
        assert.equal(calls, 1);
        assert(button.disabled);
        assert.deepEqual(messages, []);
        settle();
        await new Promise(resolve => setImmediate(resolve));
        assert.equal(calls, 1);
    }
    assert.equal(button.disabled, false);
    assert.deepEqual(messages, [[expected, expected === "sy_rebooting" ? "ok" : "err"]]);
}

(async () => {
    await scenario("open", null, "sy_reboot_pending");
    await scenario("late", null, "sy_reboot_pending");
    await scenario(null, {status:409, ok:false}, "sy_reboot_pending");
    await scenario(null, {status:500, ok:false}, "sy_reboot_unknown");
    await scenario(null, {status:200, ok:true, body:"<html>"}, "sy_reboot_unknown");
    await scenario(null, null, "sy_reboot_unknown");
    await scenario(null, {status:200, ok:true, body:""}, "sy_rebooting");
    console.log("PASS reboot during trial, rejected and missing replies, duplicate click and accepted request");
})().catch(e => { console.error(e); process.exitCode = 1; });
