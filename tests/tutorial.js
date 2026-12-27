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
assert.equal(manifest.configPage, undefined, 'configPage overrides showConfiguration');
const events = {};
const urls = [];
const messages = [];
const storage = new Map();
vm.runInNewContext(read('pebble-js-app.js'), {
  localStorage: {
    getItem: key => storage.get(key) ?? null,
    setItem: (key, value) => storage.set(key, value)
  },
  Pebble: {
    addEventListener: (name, handler) => { events[name] = handler; },
    openURL: url => urls.push(url),
    sendAppMessage: message => messages.push({ ...message })
  }
});
events.ready();
assert.equal(urls.length, 0, 'launching the watch app should not open settings');
assert.equal(messages.length, 0, 'leave the watch preference intact on first launch');
events.showConfiguration();
events.showConfiguration();
const page = fs.readFileSync(path.join(root, 'config.html'), 'utf8');
const expected = 'data:text/html;charset=utf-8,' + encodeURIComponent(page);
assert.deepEqual(urls, [expected, expected], 'each settings request opens the offline guide');
assert.doesNotMatch(page, /(?:src|href)="(?!#)|@import|url\(/i);
assert.equal(page.match(/role="img" aria-label="[^"]+"/g).length, 4);
assert.match(page, /prefers-color-scheme: light/);
assert.ok(Number.isInteger(manifest.messageKeys.DarkMode));

for (const initial of [true, false]) {
  const html = decodeURIComponent(urls.at(-1).split(',')[1]);
  const saved = html.match(/data-theme="(dark|light)"/)[1];
  const location = {};
  const classes = new Set();
  const button = { style: {}, addEventListener(name, fn) { this[name] = fn; } };
  const controls = { motion: button, theme: {}, save: { addEventListener: button.addEventListener } };
  const media = { matches: initial, addEventListener(name, fn) { this[name] = fn; } };
  vm.runInNewContext(html.match(/<script>([\s\S]*?)<\/script>/)[1], {
    window: { location, matchMedia: query => {
      assert.equal(query, '(prefers-reduced-motion: reduce)');
      return media;
    } },
    document: {
      getElementById: id => controls[id],
      body: { dataset: { theme: saved }, classList: {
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

  assert.equal(controls.theme.value, initial ? 'dark' : 'light');
  const next = initial ? 'light' : 'dark';
  controls.theme.value = next;
  controls.save.click();
  assert.equal(location.href, 'pebblejs://close#' + next);
  events.webviewclosed({ response: location.href.split('#')[1] });
  const payload = { [manifest.messageKeys.DarkMode]: next === 'dark' ? 1 : 0 };
  assert.deepEqual(messages.splice(0), [payload]);
  events.webviewclosed({ response: 'CANCELLED' });
  events.webviewclosed({});
  events.ready();
  assert.deepEqual(messages.splice(0), [payload], 'replay saved appearance on launch');
  events.showConfiguration();
  assert.ok(decodeURIComponent(urls.at(-1)).includes('data-theme="' + next + '"'));
}
console.log('Bundled guide, motion controls, theme save, cancel and replay passed.');
