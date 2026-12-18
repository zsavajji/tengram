#!/usr/bin/env node
// MentionBar.qml's find, pick, leads and take with mentions.js, against a counting model. Run from the repository root:
// node tests/ui/mentionbar_test.js
const fs = require('fs');
const vm = require('vm');
const assert = require('assert');

const qml = fs.readFileSync('app/assets/MentionBar.qml', 'utf8');
function fn(name) {
    const at = qml.indexOf('    function ' + name + '(');
    assert(at >= 0, name);
    let depth = 0;
    for (let i = qml.indexOf('{', at); ; i++) {
        if (qml[i] === '{') depth++;
        if (qml[i] === '}' && --depth === 0) return qml.slice(at, i + 1);
    }
}

function bar(people, bots) {
    const Index = {};
    vm.createContext(Index);
    vm.runInContext(fs.readFileSync('app/assets/mentions.js', 'utf8'), Index);
    const rows = [];
    const c = {
        Index, mentioned: [], count: 0, ops: 0,
        matches: {
            clear() { rows.length = 0; c.ops++; }, append(x) { rows.push(...(Array.isArray(x) ? x : [x])); c.ops++; },
            size() { return rows.length; },
        },
        field: {text: '', requestFocus() {}, editor: {cursorPosition: 0}},
        rows,
    };
    vm.createContext(c);
    for (const name of ['find', 'hide', 'pick', 'leads', 'take']) vm.runInContext(fn(name), c);
    Index.setPeople(people);
    Index.setBots(bots);
    return c;
}

const people = [
    {jid: '1', name: 'Anna Bell', user: 'anna'}, {jid: '2', name: 'Bob', user: ''}, {jid: '3', name: 'Me', user: 'me', me: true},
    {jid: '4', name: 'Gif Fan', user: 'gif'}, {jid: '5', name: 'Anna Clone', user: 'anna'}, {jid: '6', name: '', user: 'x'},
];
const bots = [{name: 'gif', title: 'GIFs'}, {name: 'bold', title: 'Bold'}];

// Ordinary typing and 1,024 deletions: the model is never touched.
{
    const c = bar(people, bots);
    let text = '';
    for (const ch of 'hello there, how are you') { text += ch; c.find(text); }
    for (let i = 0; i < 1024; i++) { text = text.slice(0, -1); c.find(text); }
    assert.equal(c.ops, 0);
    assert.equal(c.count, 0);
}
// "@" alone: bots first (whole field), then the members but self and the nameless; a username once.
{
    const c = bar(people, bots);
    c.find('@');
    assert.deepEqual(c.rows.map(r => r.user), ['gif', 'bold', 'anna', '']);
    assert(c.rows[0].bot && !c.rows[2].bot);
    assert.equal(c.count, 4);
    // Narrowing: a word of the name or the username.
    c.find('@b');
    assert.deepEqual(c.rows.map(r => r.name), ['Bold', 'Anna Bell', 'Bob']);
    // The same query again, and another giving the same rows: no model change.
    const ops = c.ops;
    c.find('@b');
    c.find('@bo');
    c.find('@bo');
    assert.deepEqual(c.rows.map(r => r.name), ['Bold', 'Bob']);
    assert.equal(c.ops, ops + 2);
    // Not the whole field: no bots.
    c.find('hi @g');
    assert.deepEqual(c.rows.map(r => r.user), ['gif']);
    assert(!c.rows[0].bot);
    // Leaving the query hides it once.
    c.find('hi @g ');
    assert.equal(c.count, 0);
    const after = c.ops;
    c.find('hi @g x');
    c.find('hi @g xy');
    assert.equal(c.ops, after);
}
// Picking keeps the member across a refresh of the people until the field empties; a bot is not remembered.
{
    const c = bar(people, bots);
    c.field.text = '@an';
    c.find(c.field.text);
    c.pick(c.rows.find(r => r.user === 'anna'));
    assert.equal(c.field.text, '@anna ');
    assert.equal(c.count, 0);
    c.Index.setPeople(people.slice(0, 2));
    c.find('@anna hi');
    assert(c.leads('@anna hi'));
    assert.deepEqual(c.take('@anna hi').map(p => p.jid), ['1']);
    c.field.text = '@g';
    c.pick({jid: '', name: 'GIFs', user: 'gif', bot: true});
    assert.equal(c.mentioned.length, 1);
    c.find('');
    assert.equal(c.mentioned.length, 0);
}
// A refreshed member list answers the next key.
{
    const c = bar(people, bots);
    c.find('@zo');
    assert.equal(c.count, 0);
    c.Index.setPeople(people.concat([{jid: '9', name: 'Zoe', user: 'zoe'}]));
    c.find('@zoe');
    assert.deepEqual(c.rows.map(r => r.jid), ['9']);
}
assert(/onCreationCompleted:\s*\{\s*Index\.setPeople\(people\)/.test(qml));
console.log('mentionbar: ok');
