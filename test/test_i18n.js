// Run with: node test/test_i18n.js
const assert = require('assert');
const fs = require('fs');
const vm = require('vm');

const read = path => fs.readFileSync(path, 'utf8');
const i18nSource = read('upload/i18n.js');
const appSource = read('upload/app.js');
const serverSource = read('src/webserver.cpp');

function load(browserLanguage, stored, storageBlocked) {
    const store = { dpv_language: stored };
    const context = {
        navigator: { language: browserLanguage },
        localStorage: {
            getItem: key => {
                if (storageBlocked) throw new Error('blocked');
                return store[key] || null;
            },
            setItem: (key, value) => {
                if (storageBlocked) throw new Error('blocked');
                store[key] = value;
            }
        },
        document: { documentElement: {}, querySelectorAll: () => [], getElementById: () => null }
    };
    vm.runInNewContext(i18nSource + '\nthis.i18n = i18n; this.language = () => currentLanguage;', context);
    context.store = store;
    return context;
}

// Language selection: stored choice, then browser language, then English
assert.strictEqual(load('de-AT').language(), 'de');
assert.strictEqual(load('fr-FR').language(), 'en');
assert.strictEqual(load('de-DE', 'en').language(), 'en');
assert.strictEqual(load('en-US', 'invalid').language(), 'en');
const blocked = load('en-US', null, true);
blocked.setLanguage('de');
assert.strictEqual(blocked.language(), 'de');

const ui = load('en-US');
assert.strictEqual(ui.t('level', { level: 3 }), 'Level 3');
ui.setLanguage('de');
assert.strictEqual(ui.store.dpv_language, 'de');
assert.strictEqual(ui.t('level', { level: 3 }), 'Stufe 3');
ui.setLanguage('xx');
assert.strictEqual(ui.language(), 'de');

// Firmware messages, nested parameters and unknown texts
const translated = message => {
    const text = ui.deviceText(message);
    return Array.isArray(text) ? ui.t(...text) : text;
};
assert.strictEqual(translated('Update failed: Stop the motor before updating\n'),
    'Update fehlgeschlagen: Motor vor dem Update stoppen');
assert.strictEqual(translated('GitHub release request failed (HTTP 404)'),
    'GitHub-Anfrage fehlgeschlagen (HTTP 404)');
assert.strictEqual(translated('Something new'), 'Something new');

// Both languages exist and use the same placeholders
const placeholders = text => (text.match(/\{\w+\}/g) || []).sort().join();
for (const [key, entry] of Object.entries(ui.i18n)) {
    assert.strictEqual(entry.length, 2, key);
    assert(entry[0] && entry[1], key + ' is empty');
    assert.strictEqual(placeholders(entry[0]), placeholders(entry[1]), key + ' placeholders');
}

// HTML: every key exists and the English fallback text matches it
const normalize = text => text.replace(/&amp;/g, '&').replace(/\s+/g, ' ').trim();
const used = new Set();
const pages = ['index', 'remote', 'settings', 'info'].map(name => ['upload/' + name + '.html', read('upload/' + name + '.html')]);
pages.push(['src/webserver.cpp', serverSource]);
for (const [name, html] of pages) {
    for (const [, key, text] of html.matchAll(/data-i18n="([^"]+)"[^>]*>([^<]*)</g)) {
        assert(ui.i18n[key], `${name}: unknown key ${key}`);
        assert.strictEqual(normalize(text), ui.i18n[key][0], `${name}: ${key}`);
        used.add(key);
    }
    for (const [, title, key] of html.matchAll(/ title="([^"]*)" data-i18n-title="([^"]+)"/g)) {
        assert(ui.i18n[key], `${name}: unknown key ${key}`);
        assert.strictEqual(normalize(title), ui.i18n[key][0], `${name}: ${key}`);
        used.add(key);
    }
    const titles = (html.match(/ title="/g) || []).length;
    assert.strictEqual((html.match(/data-i18n-title="/g) || []).length, titles, name + ': title without key');
}

// JavaScript: keys passed to the translation functions exist, and no entry is unused
const calls = /\b(?:t\(|setT\('\w+', |translateElement\(\w+, |showSettingsStatus\()(?:'(\w+)'[,)]|[^'\n]*\? '(\w+)' : '(\w+)')/g;
for (const [call, ...keys] of (appSource + serverSource).matchAll(calls)) {
    keys.filter(Boolean).forEach(key => assert(ui.i18n[key], 'unknown key in ' + call));
}
for (const key of Object.keys(ui.i18n)) {
    if (/^(device|wifi)_/.test(key) || used.has(key)) continue;
    assert(appSource.includes(`'${key}'`) || appSource.includes(`data-i18n="${key}"`) || i18nSource.includes(`['${key}'`) ||
        serverSource.includes(`'${key}'`), 'unused key ' + key);
}

// Error messages of the firmware that reach the UI have a translation
const messages = [];
for (const file of ['src/auto_update.cpp', 'src/auto_update.h', 'src/ota_update.h', 'src/webserver.cpp',
    'src/webApiLogic.h', 'src/vescBridgeLogic.h']) {
    const source = read(file);
    for (const [, text] of source.matchAll(/(?:\berror|\berrorMsg) = "([^"]+)";/g)) messages.push(text);
    for (const [, text] of source.matchAll(/\\"success\\":false,\\"error\\":\\"([^"\\]+)\\"/g)) messages.push(text);
}
assert(messages.length > 20);
for (const message of messages) {
    assert(Array.isArray(ui.deviceText(message)), 'no translation for: ' + message);
}
console.log('i18n tests passed');
