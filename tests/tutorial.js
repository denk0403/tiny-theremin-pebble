// Run after pebble build. Read the actual offline guide from the installable PBW.
const assert = require('node:assert/strict');
const { execFileSync } = require('node:child_process');
const fs = require('node:fs');
const path = require('node:path');
const vm = require('node:vm');

const root = path.resolve(__dirname, '..');
const pbw = path.join(root, 'build', 'tiny-theremin-pebble.pbw');
const read = file => execFileSync('unzip', ['-p', pbw, file], { encoding: 'utf8' });
const manifest = JSON.parse(read('appinfo.json'));
assert.ok(manifest.capabilities.includes('configurable'));
assert.equal(manifest.configPage, 'config.html');
const page = read(manifest.configPage);
assert.equal(page, fs.readFileSync(path.join(root, manifest.configPage), 'utf8'));
assert.doesNotMatch(page, /(?:src|href)="(?!#)|@import|url\(/i);
assert.equal(page.match(/role="img" aria-label="[^"]+"/g).length, 4);

for (const initial of [true, false]) {
  const classes = new Set();
  const button = { style: {}, addEventListener(name, fn) { this[name] = fn; } };
  const media = { matches: initial, addEventListener(name, fn) { this[name] = fn; } };
  vm.runInNewContext(page.match(/<script>([\s\S]*?)<\/script>/)[1], {
    window: { matchMedia: query => {
      assert.equal(query, '(prefers-reduced-motion: reduce)');
      return media;
    } },
    document: {
      getElementById: id => id === 'motion' ? button : null,
      body: { classList: {
        toggle: (name, on) => on ? classes.add(name) : classes.delete(name),
        contains: name => classes.has(name)
      } }
    }
  });
  function check(moving) {
    assert.equal(classes.has('moving'), moving);
    assert.equal(button.textContent, moving ? 'Show stills' : 'Animate');
  }
  check(!initial);
  button.click();
  check(initial);
  button.click();
  check(!initial);
  media.matches = !initial;
  media.change();
  check(initial);
}
console.log('Bundled guide, motion controls and reduced motion passed.');
