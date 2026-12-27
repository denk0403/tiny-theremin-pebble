var tutorial = require('tutorial.json');
var keys = require('message_keys');

function sendTheme(theme) {
  var settings = {};
  settings[keys.DarkMode] = theme === 'dark' ? 1 : 0;
  Pebble.sendAppMessage(settings, null, function() {
    console.log('Could not send watch theme. Will retry on next launch.');
  });
}

Pebble.addEventListener('ready', function() {
  var saved = localStorage.getItem('watchTheme');
  if (saved) sendTheme(saved);
});

// Some phones launch the watch app but never open a manifest configPage.
Pebble.addEventListener('showConfiguration', function() {
  var page = localStorage.getItem('watchTheme') === 'light'
    ? tutorial.replace('data-theme="dark"', 'data-theme="light"') : tutorial;
  Pebble.openURL('data:text/html;charset=utf-8,' + encodeURIComponent(page));
});

Pebble.addEventListener('webviewclosed', function(event) {
  var theme = event && event.response;
  if (theme !== 'dark' && theme !== 'light') return;
  localStorage.setItem('watchTheme', theme);
  sendTheme(theme);
});
