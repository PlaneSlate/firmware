'use strict';
const fs=require('fs'),assert=require('assert');
const html=fs.readFileSync('embedded/web/index.html','utf8'),app=fs.readFileSync('embedded/web/app.js','utf8');
assert.ok(!html.includes('id="use-current-location"'));
assert.ok(!html.includes('id="geolocation-status"'));
assert.ok(!app.includes('navigator.geolocation'));
assert.ok(html.includes('id="city"')&&html.includes('id="latitude"')&&html.includes('id="longitude"'));
console.log('Device location UI: browser-geolocation action removed; offline search and manual coordinates retained.');
