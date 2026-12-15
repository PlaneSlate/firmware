'use strict';
const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');
const {test} = require('node:test');
const vm = require('node:vm');

const web = path.join(__dirname, '../web');
const script = fs.readFileSync(path.join(web, 'app.js'), 'utf8');
const html = fs.readFileSync(path.join(web, 'index.html'), 'utf8');
const actions = script.slice(script.indexOf('function downloadTodayPoster('),
    script.indexOf("$('display-preview-live').addEventListener"));

function posterWeb(prepareTodayPoster) {
    const downloads = [];
    const button = {addEventListener(event, handler) { this[event] = handler; }};
    const status = {};
    const elements = {'today-poster-download': button, 'today-poster-status': status};
    vm.runInNewContext(actions, {
        t: text => text, $: id => elements[id], prepareTodayPoster,
        URL: {createObjectURL: () => 'blob:poster', revokeObjectURL() {}},
        setTimeout() {},
        document: {body: {append() {}}, createElement: () => ({
            click() { downloads.push(this.download); }, remove() {}
        })}
    });
    return {button, status, downloads};
}

test('Today over exposes only the PNG download', async () => {
    assert.match(html, /id="today-poster-download"/);
    assert.doesNotMatch(html, /today-poster-share/);
    const {button, status, downloads} = posterWeb(async () => ({
        blob: new Blob(['poster'], {type: 'image/png'}), name: 'PlaneSlate-Today-2026-11-16.png'
    }));
    const clicked = button.click();
    assert.equal(button.disabled, true);
    await clicked;
    assert.deepEqual(downloads, ['PlaneSlate-Today-2026-11-16.png']);
    assert.equal(status.textContent, '');
    assert.equal(button.disabled, false);
});

test('a failed download displays the error and can be retried', async () => {
    const {button, status, downloads} = posterWeb(async () => {
        throw new Error('No daily highlights available yet.');
    });
    await button.click();
    assert.deepEqual(downloads, []);
    assert.equal(status.textContent, 'No daily highlights available yet.');
    assert.equal(button.disabled, false);
});
