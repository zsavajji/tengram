#!/usr/bin/env node
// A tapped row of the phone's Contacts (main.qml): asked once the engine is up, called only while the tap is fresh.
// Run from the repository root: node tests/ui/contact_row_open_test.js
const fs = require('fs');
const vm = require('vm');
const assert = require('assert');
const source = fs.readFileSync('app/assets/main.qml', 'utf8');
const start = source.indexOf('    function contactRequested(');
const body = source.slice(start, source.indexOf('    function shareRequested(', start));

function app() {
    const c = {linked: false, rowPhone: '', rowCall: '', rowAsked: false, rowPage: null, top: 'list', timer: false, slow: false, pops: 0, asked: [], done: [], toasts: 0,
        count: () => 1, qsTr: t => t, chats: {chat: () => ({})}, rowFailed: {body: '', show() { c.toasts++; }},
        rowWait: {start() { c.timer = true; }, stop() { c.timer = false; }},
        rowSlow: {start() { c.slow = true; }, stop() { c.slow = false; }}, rowWaitDef: {createObject: () => ({})},
        push(p) { c.top = p; }, pop() { c.pops++; c.top = 'list'; },
        invites: {findNumber: p => c.asked.push(p)}, openRow: r => c.done.push('open ' + r.jid + ' ' + r.name),
        videoCall: j => c.done.push('video ' + j), engine: {connected: false, request: (cmd, a) => c.done.push(cmd + ' ' + a.chat)}};
    vm.createContext(c);
    vm.runInContext(body, c);
    return c;
}
let c = app(); // the tap starts the app
c.contactRequested('333', 'audio');
assert(c.timer && c.asked.length == 0);
c.engine.connected = true; c.askRow(); assert.equal(c.asked.length, 0);
c.linked = true; c.askRow(); c.askRow(); assert.deepEqual(c.asked, ['333']);
c.numberFound('333', '7', 'Anna'); c.numberFound('333', '7', 'Anna');
assert.deepEqual(c.done, ['open 7 Anna', 'call.start 7']); assert(!c.timer);
c.done = []; c.contactRequested('333', 'video'); c.numberFound('333', '7', ''); assert.deepEqual(c.done, ['open 7 ', 'video 7']);
c.done = []; c.contactRequested('333', ''); c.numberFound('333', '7', 'Anna'); assert.deepEqual(c.done, ['open 7 Anna']);
// too late: no call, and the next tap doesn't take the old answer
c.done = []; c.contactRequested('333', 'audio'); c.rowTimedOut(); assert.equal(c.toasts, 1);
c.numberFound('333', '7', 'Anna'); c.contactRequested('444', 'audio'); c.numberFound('333', '7', 'Anna'); assert.deepEqual(c.done, []);
// a slow answer: the page says so; the chat replaces it, a timeout pops it, Back gives the tap up
c = app(); c.linked = c.engine.connected = true;
c.contactRequested('333', 'audio'); assert(c.slow); c.showRowWait(); assert(c.top.call === true);
c.numberFound('333', '7', 'Anna'); assert.equal(c.pops, 0); assert.deepEqual(c.done, ['open 7 Anna', 'call.start 7']); assert(!c.slow && !c.rowPage);
c.done = []; c.contactRequested('333', ''); c.showRowWait(); assert(c.top.call === false); c.rowTimedOut(); assert.equal(c.pops, 1);
c.contactRequested('333', 'audio'); c.showRowWait(); c.top = 'list'; c.rowLeft(c.rowPage); c.numberFound('333', '7', 'Anna');
assert.deepEqual(c.done, []); assert(!c.timer && c.pops == 1);
c.showRowWait(); assert.equal(c.top, 'list'); // nothing waits
c.contactRequested('333', ''); c.showRowWait(); const first = c.rowPage; // a second tap while the page is there: its going leaves the new one alone
c.contactRequested('444', ''); assert.equal(c.pops, 2); c.rowLeft(first); assert(c.timer); c.showRowWait(); c.rowLeft(first);
c.numberFound('444', '8', 'Bob'); assert.deepEqual(c.done, ['open 8 Bob']);
c = app(); c.contactRequested('333', 'audio'); c.rowTimedOut(); assert.equal(c.toasts, 0); // not logged in
c.linked = c.engine.connected = true; c.askRow(); assert.equal(c.asked.length, 0);
console.log('contact row open: ok');
