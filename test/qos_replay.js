/* Run with node test/qos_replay.js [pa../html/app.js ...].
 * Compare the switch's queue state after command execution with rebooting
 * from the configuration produced by the real browser Save implementation. */
"use strict";

const assert = require("node:assert/strict");
const fs = require("node:fs");
const path = require("node:path");
const vm = require("node:vm");

function loadMerge(file) {
    const app = fs.readFileSync(file, "utf8");
    function section(start, stop) {
        const a = app.indexOf(start);
        const b = app.indexOf(stop, a);
        assert(a >= 0 && b > a, `Missing ${start} or ${stop} in ${file}`);
        return app.slice(a, b);
    }
    const source = section("var CONF_CMDS =", "function setDirty(") +
        section("var CONF_OVERWRITE =", "function readHistory(");
    return vm.runInNewContext(source + "\nmergeConf", {}, {filename: file});
}

// A strict lower queue promotes Q7. Reweighting that lower queue leaves
// Q7 alone. A direct Q7 demotion is illegal until all lower queues are weighted.
function replay(lines) {
    const ports = Array.from({length: 6}, () => Array(8).fill("1"));
    for (const line of lines) {
        const m = /^qos queue ([1-6]) ([0-7]) (sp|[1-9]\d?|1[01]\d|12[0-7])$/.exec(line);
        assert(m, `Unexpected saved command ${line}`);
        const q = ports[Number(m[1]) - 1];
        const index = Number(m[2]);
        if (index === 7 && m[3] !== "sp" && q.slice(0, 7).includes("sp"))
            return null;
        q[index] = m[3];
        if (m[3] === "sp") q[7] = "sp";
    }
    return ports;
}

function run(file) {
    const merge = loadMerge(file);
    const commands = ["0 1", "0 sp", "1 1", "1 sp", "7 4", "7 sp"]
        .map(s => "qos queue 1 " + s);
    let splits = 0;
    function check(base, edits, expected) {
        const saved = merge(base, [edits.join("\n")]);
        assert.deepEqual(replay(saved), expected, JSON.stringify({base, edits, saved}));
    }
    function visit(lines) {
        const expected = replay(lines);
        if (!expected) return; // rejected commands never enter the history
        if (lines.length < 5) {
            for (const cmd of commands) visit(lines.concat(cmd));
            return;
        }
        for (let i = 0; i < lines.length; i++) {
            const base = lines.slice(0, i);
            const edits = lines.slice(i);
            // Imports can contain repeated keys. A previous Save compacts them.
            check(base, edits, expected);
            check(merge([], [base.join("\n")]), edits, expected);
            splits++;
        }
    }

    // A later explicit Q7 weight must beat the old, implicit promotion.
    // A Q7 command on another port must never suppress a promotion here.
    const base = ["qos queue 6 2 sp", "qos queue 6 2 1", "qos queue 6 7 4"];
    const edit = ["qos queue 6 2 2"];
    check(base, edit, replay(base.concat(edit)));
    const other = ["qos queue 6 2 sp", "qos queue 1 7 4"];
    check(other, edit, replay(other.concat(edit)));

    visit([]);
    assert.equal(splits, 27780);
    console.log(`PASS ${file}: ${splits} imported and ${splits} compacted saves, 2 targeted cases`);
}

const files = process.argv.slice(2);
if (!files.length) files.push(path.resolve(__dirname, "../html/app.js"));
for (const file of files) run(file);
