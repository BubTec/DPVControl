// Run with: node test/test_ledbar_sliders.js
const assert = require('assert');
const fs = require('fs');
const vm = require('vm');

const source = fs.readFileSync('upload/app.js', 'utf8');
const start = source.indexOf('const ledBarSliderLimits');
const end = source.indexOf('// Build the lamp brightness sliders', start);
assert(start >= 0 && end > start);
const elements = {};
for (const id of ['ledBarBrightness', 'ledBarBrightnessSecond']) {
    elements[id] = { dataset: {}, value: '' };
    elements[id + 'Value'] = { textContent: '' };
    elements[id + 'Legacy'] = { textContent: '' };
}
const setText = (id, text) => { elements[id].textContent = text; };
const context = {
    document: { getElementById: id => elements[id] },
    setText: setText,
    setT: (id, key, params) => setText(id, key + ' ' + params.value)
};
vm.runInNewContext(source.slice(start, end) + '\nthis.updateSlider = updateLedBarSlider;', context);

for (const [id, limit, initial, percent] of [
    ['ledBarBrightness', 50, 15, 30],
    ['ledBarBrightnessSecond', 25, 3, 12]
]) {
    const slider = elements[id];
    context.updateSlider(id, initial);
    assert.strictEqual(Number(slider.value), percent);
    assert.strictEqual(Number(slider.dataset.rawValue), initial);
    context.updateSlider(id, 150);
    assert.strictEqual(Number(slider.value), 100);
    assert.strictEqual(Number(slider.dataset.rawValue), 150);
    assert.strictEqual(elements[id + 'Legacy'].textContent, 'ledBarLegacy 150');
    slider.value = '0';
    slider.oninput();
    assert.strictEqual(Number(slider.dataset.rawValue), 0);
    assert.strictEqual(elements[id + 'Legacy'].textContent, '');
    slider.value = '100';
    slider.oninput();
    assert.strictEqual(Number(slider.dataset.rawValue), limit);
}
console.log('LED bar slider tests passed');
