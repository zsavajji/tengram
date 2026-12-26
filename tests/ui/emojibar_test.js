#!/usr/bin/env node
// EmojiBar.qml's find, finish and pick against mocks. Run from the repository root: node tests/ui/emojibar_test.js
const fs = require('fs');
const vm = require('vm');
const assert = require('assert');

const qml = fs.readFileSync('app/assets/EmojiBar.qml', 'utf8');
function fn(name) {
    const at = qml.indexOf('    function ' + name + '(');
    assert(at >= 0, name);
    let depth = 0;
    for (let i = qml.indexOf('{', at); ; i++) {
        if (qml[i] === '{') depth++;
        if (qml[i] === '}' && --depth === 0) return qml.slice(at, i + 1);
    }
}

function bar() {
    const rows = [];
    const c = {
        shown: '', count: 0, ops: 0, swaps: 0, used: [], asked: [], rows,
        matches: {clear() { rows.length = 0; c.ops++; }, append(x) { rows.push(...x); c.ops++; }},
        swap: {start() { c.swaps++; }},
        emojis: {
            search(t, n) { c.asked.push(t); return 'heart'.startsWith(t) ? [{emoji: '❤️', code: 'heart'}, {emoji: '😍', code: 'heart_eyes'}] : []; },
            byCode(t) { return t.toLowerCase() === 'heart' ? '❤️' : t === '+1' ? '👍' : ''; },
            use(e) { c.used.push(e); },
        },
        field: {text: '', requestFocus() {}, editor: {cursorPosition: 0}},
    };
    vm.createContext(c);
    for (const name of ['find', 'finish', 'pick', 'put']) vm.runInContext(fn(name), c);
    c.type = text => { c.field.text = text; c.find(text); };
    return c;
}

// Two letters open it; a smiley, a time, a link and a word before the ":" don't.
{
    const c = bar();
    for (const t of ['hello', ':', ':h', ':D', ':)', 'at 10:30', 'http://x', 'note:he', '::he', ': he']) c.type(t);
    assert.deepEqual(c.asked, []);
    assert.equal(c.ops, 0);
    c.type('hi :he');
    assert.equal(c.count, 2);
    const ops = c.ops;
    c.find('hi :he'); // the same name again: the list is left alone
    assert.equal(c.ops, ops);
    c.type('hi :hex');
    assert.equal(c.count, 0);
    c.type('hi :hexa'); // none before, none now
    assert.equal(c.ops, ops + 1);
}
// A tap writes the emoji where the name was.
{
    const c = bar();
    c.type('ti amo :hea');
    c.pick('❤️');
    assert.equal(c.field.text, 'ti amo ❤️');
    assert.equal(c.count, 0);
    assert.deepEqual(c.used, ['❤️']);
    assert.equal(c.field.editor.cursorPosition, c.field.text.length);
}
// A whole shortcode turns by itself, once the field is done; an unknown one stays.
{
    const c = bar();
    c.type('ti amo :heart:');
    assert.equal(c.swaps, 1);
    assert.equal(c.field.text, 'ti amo :heart:');
    c.finish();
    assert.equal(c.field.text, 'ti amo ❤️');
    c.type(':+1:');
    c.finish();
    assert.equal(c.field.text, '👍');
    c.type('a :nothing:');
    c.finish();
    assert.equal(c.field.text, 'a :nothing:');
    c.type(':heart: x'); // typed on before the tick
    c.finish();
    assert.equal(c.field.text, ':heart: x');
    const swaps = c.swaps;
    c.type('10:30:');
    assert.equal(c.swaps, swaps);
}
console.log('emojibar: ok');
