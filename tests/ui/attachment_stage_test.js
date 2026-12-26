#!/usr/bin/env node
// Staging a file to send: ChatInput.qml's and SendFilesPage.qml's own functions, run against mocks.
// Run from the repository root: node tests/ui/attachment_stage_test.js
const fs = require('fs');
const vm = require('vm');
const assert = require('assert');

// The text of `function name(...) {...}` in a QML file, by its braces.
function fn(source, name) {
    const at = source.indexOf('    function ' + name + '(');
    assert(at >= 0, name + ' not found');
    let depth = 0;
    for (let i = source.indexOf('{', at); i < source.length; i++) {
        if (source[i] === '{') depth++;
        if (source[i] === '}' && --depth === 0) return source.slice(at, i + 1);
    }
    throw new Error(name + ': no end');
}

const input = fs.readFileSync('app/assets/ChatInput.qml', 'utf8');
const filesQml = fs.readFileSync('app/assets/SendFilesPage.qml', 'utf8');

function chatInput() {
    const c = {
        calls: [], requests: [], fail: -1,
        staged: '', stagedPng: '', stagedInfo: {}, stagedPhoto: {}, stageTicket: 0,
        sendWhenReady: false, pendingText: '', pendingQuote: '', pendingAsFile: false, pendingOnce: false,
        topic: 0, thread: '', picking: false, filesPage: null,
        composer: {text: '', requestFocus() {}},
        mentionBar: {take() { return []; }},
        messages: {followOwn: false},
        chat: {jid: 'chat'},
        nav: {top: null, pop() {}},
        tickets: 0,
        opener: {
            prepare(path, preview) { c.calls.push(['prepare', path, preview]); return ++c.tickets; },
            dropPrepared(t) { c.calls.push(['drop', t]); },
            videoPoster() { return 'poster'; },
        },
        engine: {request(cmd, args) {
            c.requests.push([cmd, args]);
            return c.requests.length - 1 === c.fail ? '' : String(c.requests.length);
        }},
        chatCtl: {
            editing: false, quote: 'q',
            quoteId() { return this.quote; }, cancelReply() { this.quote = ''; }, forcedReplySent() {},
            send(text) { c.calls.push(['text', text]); return true; },
            messages: {toLiveEnd() {}},
        },
        bar: {asFile: false, once: false},
        stagedBar() { return c.bar; },
        offline() { c.calls.push(['offline']); },
    };
    c.input = c;
    // QML's computed property, by hand.
    Object.defineProperty(c, 'stagedJpeg', {get() { return c.stagedPng === '' && /\.jpe?g$/i.test(c.staged); }});
    vm.createContext(c);
    for (const name of ['send', 'fileArgs', 'sendStaged', 'sendFiles', 'stage', 'prepared', 'unstage', 'edited'])
        vm.runInContext(fn(input, name), c);
    return c;
}

const photo = {width: 10, height: 20, thumb: 't'};
const ready = (path, png) => ({path, png: png || '', info: {name: path, sizeText: '1 KB', picture: true}, photo, preview: ''});
const sends = c => c.requests.filter(r => r[0] === 'media.send' || r[0] === 'media.album');

// Send before the PNG is ready: it goes once, as the JPEG, with the caption, reply and photo info it was pressed with.
{
    const c = chatInput();
    c.stage('/a.png');
    assert.deepEqual(c.calls[0], ['prepare', '/a.png', false]);
    assert.equal(c.stagedInfo.name, 'a.png');
    c.composer.text = 'caption';
    c.send();
    c.send();
    assert.equal(sends(c).length, 0);
    c.prepared(1, ready('/conv.jpg', '/a.png'));
    assert.equal(sends(c).length, 1);
    const args = sends(c)[0][1];
    assert.equal(args.path, '/conv.jpg');
    assert.equal(args.caption, 'caption');
    assert.equal(args.quote, 'q');
    assert.equal(args.width, 10);
    assert.equal(args.thumb, 't');
    assert.equal(c.composer.text, '');
    assert.equal(c.staged, '');
    c.prepared(1, ready('/conv.jpg', '/a.png')); // a late repeat sends nothing
    assert.equal(sends(c).length, 1);
}
// As a file: the PNG itself goes.
{
    const c = chatInput();
    c.stage('/a.png');
    c.prepared(1, ready('/conv.jpg', '/a.png'));
    c.bar.asFile = true;
    c.send();
    assert.equal(sends(c)[0][1].path, '/a.png');
}
// Caption, reply or file mode changed after an early Send: nothing goes, the file stays staged.
for (const change of ['text', 'quote', 'file', 'once']) {
    const c = chatInput();
    c.stage('/a.jpg');
    c.composer.text = 'caption';
    c.send();
    if (change === 'text') c.composer.text = 'new';
    if (change === 'quote') c.chatCtl.quote = 'other';
    if (change === 'file') c.bar.asFile = true;
    if (change === 'once') c.bar.once = true;
    c.prepared(1, ready('/a.jpg'));
    assert.equal(sends(c).length, 0, change);
    assert.equal(c.staged, '/a.jpg');
    assert(!c.sendWhenReady);
}
// Unstaged or replaced before it is ready: the old answer is dropped and sends nothing.
{
    const c = chatInput();
    c.stage('/a.jpg');
    c.send();
    c.unstage();
    assert(c.calls.some(x => x[0] === 'drop' && x[1] === 1));
    c.prepared(1, ready('/a.jpg'));
    assert.equal(sends(c).length, 0);
    assert.equal(c.staged, '');
}
{
    const c = chatInput();
    c.stage('/a.jpg');
    c.composer.text = 'x';
    c.send();
    c.stage('/b.jpg');
    c.prepared(1, ready('/a.jpg'));
    assert.equal(c.staged, '/b.jpg');
    c.prepared(2, ready('/b.jpg'));
    assert.equal(sends(c).length, 0); // the Send was for the other file
    c.send();
    assert.equal(sends(c)[0][1].path, '/b.jpg');
}
// View once: the photo goes with it, stays with it through the editor, and the next file doesn't have it.
{
    const c = chatInput();
    c.stage('/a.jpg');
    c.prepared(1, ready('/a.jpg'));
    c.bar.once = true;
    c.edited('/a-edited.jpg');
    c.prepared(2, ready('/a-edited.jpg'));
    c.send();
    assert.equal(sends(c)[0][1].path, '/a-edited.jpg');
    assert.equal(sends(c)[0][1].once, true);
    c.stage('/b.jpg');
    c.prepared(3, ready('/b.jpg'));
    c.send();
    assert(!('once' in sends(c)[1][1]));
}
// An unreadable file goes.
{
    const c = chatInput();
    c.stage('/gone.jpg');
    c.prepared(1, {});
    assert.equal(c.staged, '');
}
// Another chat drops an early Send.
assert(/onChatChanged:\s*sendWhenReady = false/.test(input));
assert(/onTopicChanged:\s*sendWhenReady = false/.test(input));
assert(/onThreadChanged:\s*sendWhenReady = false/.test(input));

// 12 photos as albums: 10 and 2. The second request fails: the 10 that went leave the page with the caption and reply.
{
    const c = chatInput();
    const page = {sentIdx: null, sent(ix) { this.sentIdx = ix.slice(); }};
    c.filesPage = page;
    c.nav.top = page;
    c.fail = 1;
    const items = [];
    for (let i = 0; i < 12; i++) items.push(ready('/p' + i + '.jpg'));
    c.sendFiles(items, true, false, 'cap');
    assert.equal(c.requests.length, 2);
    assert.equal(c.requests[0][0], 'media.album');
    assert.equal(c.requests[0][1].items.length, 10);
    assert.equal(c.requests[0][1].caption, 'cap');
    assert.deepEqual(page.sentIdx, [0, 1, 2, 3, 4, 5, 6, 7, 8, 9]);
    assert.equal(c.chatCtl.quote, '');
    assert(c.calls.some(x => x[0] === 'offline'));
}
// Classes in order of first appearance, ten to an album.
{
    const c = chatInput();
    const items = [ready('/1.jpg'), {path: '/s.mp3', png: '', info: {picture: false}, photo: {}}, ready('/2.jpg')];
    c.sendFiles(items, true, false, '');
    assert.equal(c.requests.length, 2);
    assert.deepEqual(c.requests[0][1].items.map(x => x.path), ['/1.jpg', '/2.jpg']);
    assert.equal(c.requests[1][1].path, '/s.mp3');
}

// Several, view once: one message each whatever `group` says, and a file that can't be view-once goes as it is.
{
    const c = chatInput();
    const items = [ready('/1.jpg'), {path: '/s.mp3', png: '', info: {picture: false}, photo: {}}, ready('/2.jpg')];
    c.sendFiles(items, true, false, '', true);
    assert.deepEqual(c.requests.map(r => [r[0], r[1].path, !!r[1].once]),
                     [['media.send', '/1.jpg', true], ['media.send', '/s.mp3', false], ['media.send', '/2.jpg', true]]);
}

// SendFilesPage: files show in the order picked whatever order they are ready in; an early Send goes once, when the last is ready.
function filesPage() {
    const list = [];
    const p = {
        files: {
            clear() { list.length = 0; }, append(x) { list.push(x); }, size() { return list.length; },
            value(i) { return list[i]; }, replace(i, x) { list[i] = x; }, removeAt(i) { list.splice(i, 1); },
        },
        list, sentWith: [], dropped: [], tickets: 0,
        media: {prepare() { return ++p.tickets; }, dropPrepared(t) { p.dropped.push(t); }, editPicture() {}},
        nav: {top: null, pop() { p.popped = true; }},
        captionField: {text: ' cap '},
        group: true, asFile: false, editing: -1,
        sendWhenReady: false, pendingGroup: false, pendingAsFile: false, pendingOnce: false, once: false, pendingCaption: '',
        send(items, group, asFile, caption) { p.sentWith.push([items.map(x => x.path), group, asFile, caption]); },
    };
    p.page = p;
    p.nav.top = p;
    vm.createContext(p);
    for (const name of ['waiting', 'entry', 'prepared', 'ready', 'trySend', 'forget', 'drop', 'edited', 'sent', 'all'])
        vm.runInContext(fn(filesQml, name), p);
    vm.runInContext('function start(paths) { files.clear(); for (var i = 0; i < paths.length; i++) files.append(waiting(paths[i])); }', p);
    return p;
}
{
    const p = filesPage();
    p.start(['/a.jpg', '/b.png', '/c.mp4']);
    p.prepared(3, ready('/c.mp4'));
    p.prepared(1, ready('/a.jpg'));
    p.trySend();
    p.trySend();
    assert.equal(p.sentWith.length, 0);
    p.prepared(2, ready('/b-conv.jpg', '/b.png'));
    assert.equal(p.sentWith.length, 1);
    assert.deepEqual(p.sentWith[0], [['/a.jpg', '/b-conv.jpg', '/c.mp4'], true, false, 'cap']);
}
{
    const p = filesPage();
    p.start(['/a.jpg', '/b.jpg']);
    p.trySend();
    p.drop(1); // a file dropped while waiting: the Send is dropped too
    assert.deepEqual(p.dropped, [2]);
    p.prepared(1, ready('/a.jpg'));
    assert.equal(p.sentWith.length, 0);
    p.trySend();
    assert.equal(p.sentWith.length, 1);
}
{
    const p = filesPage();
    p.start(['/a.jpg', '/gone.jpg']);
    p.trySend();
    p.group = false; // a toggle changed after Send
    p.prepared(2, {});
    p.prepared(1, ready('/a.jpg'));
    assert.equal(p.list.length, 1);
    assert.equal(p.sentWith.length, 0);
}
{
    const p = filesPage();
    p.start(['/a.jpg', '/b.jpg', '/c.jpg']);
    p.prepared(1, ready('/a.jpg'));
    p.prepared(2, ready('/b.jpg'));
    p.prepared(3, ready('/c.jpg'));
    p.sent([0, 2]);
    assert.deepEqual(p.all().map(x => x.path), ['/b.jpg']);
    assert.equal(p.captionField.text, '');
}
console.log('attachment stage: ok');
