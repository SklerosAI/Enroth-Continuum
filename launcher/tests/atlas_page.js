// Runs the Atlas page script against a minimal fake DOM and checks the play and recording controls.
// Usage: node launcher/tests/atlas_page.js
'use strict';
const assert = require('assert');
const fs = require('fs');
const path = require('path');
const vm = require('vm');

const html = fs.readFileSync(path.join(__dirname, '../Atlas/index.html'), 'utf8');
const script = html.match(/<script>([\s\S]*)<\/script>/)[1];

function element(id) {
  return {
    id, textContent: '', disabled: html.includes(`id="${id}" disabled`), hidden: false, value: '', open: false,
    dataset: {}, listeners: {},
    setAttribute(name, value) { this[name] = value; },
    classList: {toggle() {}},
    append() {}, replaceChildren() {}, querySelectorAll() { return []; },
    addEventListener(type, handler) { this.listeners[type] = handler; },
    click() { this.listeners.click?.({currentTarget: this, preventDefault() {}}); },
  };
}
const declaredIds = new Set([...html.matchAll(/\bid="([^"]+)"/g)].map(match => match[1]));
const elements = {};
const sent = [];
const document = {
  getElementById(id) { return declaredIds.has(id) ? (elements[id] ??= element(id)) : null; },
  createElement() { return element(''); },
  querySelectorAll() { return []; },
};
const window = {webkit: {messageHandlers: {atlas: {postMessage: action => sent.push(action)}}}};
vm.runInNewContext(script, {document, window});

const titles = {mm6: false, mm7: true, mm8: false};
function state(overrides) {
  return {
    data: titles, paths: {}, saves: [], running: false, runningBuild: '', mm6Available: false, mm8Available: false, upstreamAvailable: false,
    recordingFinalizing: false, recordingEnabled: false, recordVideo: false, recordDiagnostics: false,
    recordingPath: '', recordingSession: '', modsEnabled: false, vendorRefreshOnEntry: false,
    mm6VendorRefreshOnEntry: false, allArtifactsStorage: false, chestReroll: false, monsterLootReroll: false,
    mm6AllArtifacts: false, mm6ChestReroll: false, mm6MonsterLootReroll: false,
    dragoonClass: false,
    portraits: [false, false, false, false], portraitMoods: [{}, {}, {}, {}],
    creationBudgets: {
      mm6: {enabled: false, pool: 50, partySize: 4, minimumPool: 40, maximumPool: 800},
      mm7: {enabled: true, pool: 50, partySize: 4, minimumPool: 40, maximumPool: 800},
      mm8: {enabled: true, pool: 15, partySize: 1, minimumPool: 10, maximumPool: 200},
    },
    armor: {saved: false}, ...overrides,
  };
}
const mm6 = document.getElementById('play-mm6');

// Artwork selection is independent of MM7 private mods and can be turned off when a pack goes missing.
const artwork = document.getElementById('mm6-generated-art-toggle');
window.Atlas.receive(state({}));
assert.strictEqual(artwork.disabled, true);
assert.strictEqual(artwork.textContent, 'Use upscaled artwork');
document.getElementById('mm6-generated-art-choose').click();
assert.strictEqual(sent.at(-1), 'choose-mm6-generated-art');
window.Atlas.receive(state({mm6GeneratedArtReady: true, mm6GeneratedArtSummary: 'Preview · 8 replaced assets'}));
assert.strictEqual(artwork.disabled, false);
artwork.click();
assert.strictEqual(sent.at(-1), 'mm6-generated-art-on');
window.Atlas.receive(state({mm6GeneratedArtReady: true, mm6GeneratedArtEnabled: true}));
assert.strictEqual(artwork.textContent, 'Use original artwork');
artwork.click();
assert.strictEqual(sent.at(-1), 'mm6-generated-art-off');
window.Atlas.receive(state({mm6GeneratedArtReady: false, mm6GeneratedArtEnabled: true}));
assert.strictEqual(artwork.disabled, false);
assert.strictEqual(document.getElementById('mm6-generated-art-status').textContent, 'Pack unavailable');
window.Atlas.receive(state({running: true, mm6GeneratedArtReady: true}));
assert.strictEqual(artwork.disabled, true);
assert.strictEqual(document.getElementById('mm6-generated-art-choose').disabled, true);
window.Atlas.receive(state({}));
document.getElementById('mm7-generated-art-choose').click();
assert.strictEqual(sent.at(-1), 'choose-mm7-generated-art');
window.Atlas.receive(state({mm7GeneratedArtReady: true}));
document.getElementById('mm7-generated-art-toggle').click();
assert.strictEqual(sent.at(-1), 'mm7-generated-art-on');
window.Atlas.receive(state({mm7GeneratedArtReady: true, mm7GeneratedArtEnabled: true}));
assert.strictEqual(document.getElementById('mm7-generated-art-status').textContent, 'Upscaled artwork');
assert.strictEqual(document.getElementById('mm6-generated-art-status').textContent, 'Original artwork');

// MM8 artwork has an independent selection and leaves sibling title preferences alone.
window.Atlas.receive(state({mm8GeneratedArtReady: true}));
document.getElementById('mm8-generated-art-choose').click();
assert.strictEqual(sent.at(-1), 'choose-mm8-generated-art');
document.getElementById('mm8-generated-art-toggle').click();
assert.strictEqual(sent.at(-1), 'mm8-generated-art-on');
window.Atlas.receive(state({mm8GeneratedArtReady: true, mm8GeneratedArtEnabled: true}));
assert.strictEqual(document.getElementById('mm8-generated-art-status').textContent, 'Upscaled artwork');
assert.strictEqual(document.getElementById('mm7-generated-art-status').textContent, 'Original artwork');
window.Atlas.receive(state({mm8GeneratedArtReady: false, mm8GeneratedArtSummary: 'An updated MM8 helper is required.'}));
assert.strictEqual(document.getElementById('mm8-generated-art-toggle').disabled, true);
assert.match(document.getElementById('mm8-generated-art-summary').textContent, /updated MM8 helper/);
window.Atlas.receive(state({running: true, mm8GeneratedArtReady: true}));
assert.strictEqual(document.getElementById('mm8-generated-art-toggle').disabled, true);

// Official campaign cards expose only the three title-owned launch actions.
assert.strictEqual(document.getElementById('play-openenroth'), null);
assert.strictEqual(document.getElementById('openenroth-note'), null);
for (const title of ['mm6', 'mm7', 'mm8']) {
  assert(html.includes(`src="${title}.png"`), `${title} has local campaign artwork`);
}
assert.match(html, /MM6 alpha/);
window.Atlas.receive(state({}));
assert.strictEqual(document.getElementById('play-mm7').disabled, false);
assert.strictEqual(mm6.disabled, true);

// MM6 is enabled only when both its title-locked helper and data are available.
window.Atlas.receive(state({data: {...titles, mm6: true}, mm6Available: true}));
assert.strictEqual(mm6.disabled, false);
mm6.click();
assert.strictEqual(sent.at(-1), 'play-mm6');

// MM7 retains its own launch action and every title is busy while a helper runs.
document.getElementById('play-mm7').click();
assert.strictEqual(sent.at(-1), 'play-mm7');
window.Atlas.receive(state({running: true, runningBuild: 'mm7'}));
assert.strictEqual(document.getElementById('play-mm7').disabled, true);
assert.strictEqual(mm6.disabled, true);
assert.strictEqual(document.getElementById('record-diagnostics-toggle').disabled, true);

// Diagnostics are the sole recording control. Unknown DOM ids must return null, as in WebKit.
window.Atlas.receive(state({recordVideo: false, recordDiagnostics: true}));
assert.strictEqual(document.getElementById('record-diagnostics-toggle').textContent, 'Turn off');
document.getElementById('record-diagnostics-toggle').click();
assert.strictEqual(sent.at(-1), 'record-diagnostics-off');
assert.ok(!html.includes('id="record-video-toggle"'));
assert.ok(html.includes('MM6, MM7 and MM8'));
assert.ok(html.includes('Video recording is off.'));

// The MM7 artifact/storage preference is saved independently, but applies only with Private mods.
window.Atlas.receive(state({modsEnabled: false, allArtifactsStorage: true}));
assert.strictEqual(document.getElementById('all-artifacts-storage-toggle').textContent, 'Turn off');
assert.match(document.getElementById('all-artifacts-storage-status').textContent, /enable Private mods/);
document.getElementById('all-artifacts-storage-toggle').click();
assert.strictEqual(sent.at(-1), 'all-artifacts-storage-off');
window.Atlas.receive(state({modsEnabled: true, allArtifactsStorage: false}));
assert.strictEqual(document.getElementById('all-artifacts-storage-toggle').textContent, 'Turn on');
assert.match(document.getElementById('all-artifacts-storage-status').textContent, /normal artifact cap/);
document.getElementById('all-artifacts-storage-toggle').click();
assert.strictEqual(sent.at(-1), 'all-artifacts-storage-on');

assert(!html.includes('id="chest-reroll-toggle"'), 'Chest reroll is part of Fortune\'s Turn');
// A saved chest-only preference migrates to the unified Fortune control.
window.Atlas.receive(state({chestReroll: true}));
assert.strictEqual(document.getElementById('monster-loot-reroll-toggle').textContent, 'Turn off');
document.getElementById('monster-loot-reroll-toggle').click();
assert.strictEqual(sent.at(-1), 'monster-loot-reroll-off');

window.Atlas.receive(state({modsEnabled: false, monsterLootReroll: true}));
assert.strictEqual(document.getElementById('monster-loot-reroll-toggle').textContent, 'Turn off');
assert.match(document.getElementById('monster-loot-reroll-status').textContent, /enable Private mods/);
document.getElementById('monster-loot-reroll-toggle').click();
assert.strictEqual(sent.at(-1), 'monster-loot-reroll-off');
window.Atlas.receive(state({modsEnabled: true, monsterLootReroll: false}));
document.getElementById('monster-loot-reroll-toggle').click();
assert.strictEqual(sent.at(-1), 'monster-loot-reroll-on');

// The MM6 All Artifacts toggle saves MM6's own choice, which applies without Private mods and leaves MM7's alone.
const mm6ArtifactsToggle = document.getElementById('mm6-all-artifacts-toggle');
const mm6ArtifactsStatus = document.getElementById('mm6-all-artifacts-status');
window.Atlas.receive(state({mm6AllArtifacts: true}));
assert.strictEqual(mm6ArtifactsToggle.textContent, 'Turn off');
assert.strictEqual(mm6ArtifactsStatus.textContent, 'On for next MM6 launch');
assert.strictEqual(document.getElementById('all-artifacts-storage-toggle').textContent, 'Turn on');
mm6ArtifactsToggle.click();
assert.strictEqual(sent.at(-1), 'mm6-all-artifacts-off');
window.Atlas.receive(state({modsEnabled: true, allArtifactsStorage: true}));
assert.strictEqual(mm6ArtifactsToggle.textContent, 'Turn on');
assert.strictEqual(mm6ArtifactsStatus.textContent, 'Off · normal artifact cap');
mm6ArtifactsToggle.click();
assert.strictEqual(sent.at(-1), 'mm6-all-artifacts-on');

// MM6 Fortune's Turn applies without Private mods and leaves MM7's choice alone.
for (const [name, key, mm7Name, off] of [['mm6-monster-loot-reroll', 'mm6MonsterLootReroll', 'monster-loot-reroll',
                                           'Off · normal rewards']]) {
  const toggle = document.getElementById(`${name}-toggle`);
  const status = document.getElementById(`${name}-status`);
  window.Atlas.receive(state({[key]: true}));
  assert.strictEqual(toggle.textContent, 'Turn off');
  assert.strictEqual(status.textContent, 'On for next MM6 launch');
  assert.strictEqual(document.getElementById(`${mm7Name}-toggle`).textContent, 'Turn on');
  toggle.click();
  assert.strictEqual(sent.at(-1), `${name}-off`);
  window.Atlas.receive(state({modsEnabled: true, chestReroll: true, monsterLootReroll: true}));
  assert.strictEqual(toggle.textContent, 'Turn on');
  assert.strictEqual(status.textContent, off);
  toggle.click();
  assert.strictEqual(sent.at(-1), `${name}-on`);
}

// A chest-only MM6 preference also migrates to Fortune without enabling MM7.
window.Atlas.receive(state({mm6ChestReroll: true}));
assert.strictEqual(document.getElementById('mm6-monster-loot-reroll-toggle').textContent, 'Turn off');
assert.strictEqual(document.getElementById('monster-loot-reroll-toggle').textContent, 'Turn on');
document.getElementById('mm6-monster-loot-reroll-toggle').click();
assert.strictEqual(sent.at(-1), 'mm6-monster-loot-reroll-off');

// The vendor toggle saves a choice for each title. MM6 applies its own without Private mods, MM7 only with them.
const vendorToggle = document.getElementById('vendor-refresh-toggle');
const vendorStatus = document.getElementById('vendor-refresh-status');
window.Atlas.receive(state({modsEnabled: false, vendorRefreshOnEntry: true, mm6VendorRefreshOnEntry: true}));
assert.strictEqual(vendorToggle.textContent, 'Turn off');
assert.strictEqual(vendorStatus.textContent, 'On for next MM6 launch · enable Private mods for MM7');
vendorToggle.click();
assert.strictEqual(sent.at(-1), 'vendor-refresh-off');
window.Atlas.receive(state({modsEnabled: true, vendorRefreshOnEntry: true, mm6VendorRefreshOnEntry: true}));
assert.strictEqual(vendorStatus.textContent, 'On for next MM6 and MM7 launch');
window.Atlas.receive(state({modsEnabled: true, vendorRefreshOnEntry: true}));
assert.strictEqual(vendorStatus.textContent, 'On for next MM7 launch');
window.Atlas.receive(state({mm6VendorRefreshOnEntry: true}));
assert.strictEqual(vendorToggle.textContent, 'Turn off');
assert.strictEqual(vendorStatus.textContent, 'On for next MM6 launch');
window.Atlas.receive(state({modsEnabled: true}));
assert.strictEqual(vendorToggle.textContent, 'Turn on');
assert.strictEqual(vendorStatus.textContent, 'Off · normal refresh schedule');
vendorToggle.click();
assert.strictEqual(sent.at(-1), 'vendor-refresh-on');


assert(html.includes('id="dragoon-class-toggle"'), 'Dragoon stays a separate MM7 option');
window.Atlas.receive(state({dragoonClass: true, modsEnabled: false}));
assert.strictEqual(document.getElementById('dragoon-class-toggle').textContent, 'Turn off');
assert.match(document.getElementById('dragoon-class-status').textContent, /enable Private mods/);
document.getElementById('dragoon-class-toggle').click();
assert.strictEqual(sent.at(-1), 'dragoon-class-off');
window.Atlas.receive(state({dragoonClass: false, modsEnabled: true}));
assert.strictEqual(document.getElementById('dragoon-class-toggle').textContent, 'Turn on');
document.getElementById('dragoon-class-toggle').click();
assert.strictEqual(sent.at(-1), 'dragoon-class-on');
console.log('Atlas page checks passed');

// MM8 requires its own helper and data.
assert(html.includes('id="play-mm8"'), 'MM8 has a distinct campaign button');
assert(html.includes('id="mm8-note"'), 'MM8 has a visible separate profile note');
// The MM8 card showed two grey buttons, Play MM8 and Explore campaign, instead of one blue Play button.
const cards = [...html.matchAll(/<article class="card[^"]*">([\s\S]*?)<\/article>/g)].map(match => match[1]);
assert.strictEqual(cards.length, 3);
for (const [index, title] of ['mm6', 'mm7', 'mm8'].entries()) {
  const buttons = [...cards[index].matchAll(/<button[^>]*>/g)].map(match => match[0]);
  assert.strictEqual(buttons.length, 1, `${title} card has one button`);
  assert.match(buttons[0], new RegExp(`class="play" id="play-${title}"`), `${title} card button is the primary Play button`);
  assert.match(cards[index], new RegExp(`<p class="minor campaign-note"[^>]*>[^<]*</p><div class="actions"><button class="play" id="play-${title}"`),
    `${title} card places its Play button after the note`);
}
assert.doesNotMatch(html, /Explore campaign|data-detail/);
const mm8 = document.getElementById('play-mm8');
const mm8Note = document.getElementById('mm8-note');
for (const dataReady of [false, true]) {
  window.Atlas.receive(state({mm8Available: false, data: {...titles, mm8: dataReady}}));
  assert.strictEqual(mm8.disabled, true);
  assert.strictEqual(mm8.hidden, false);
  assert.strictEqual(mm8.textContent, dataReady ? 'Play MM8' : 'Choose MM8 data');
}
// The MM8 card offered Choose MM8 data on a disabled button that could only ever send play-mm8.
window.Atlas.receive(state({mm8Available: true, data: {...titles, mm8: false}}));
assert.strictEqual(mm8.disabled, false);
assert.strictEqual(mm8.textContent, 'Choose MM8 data');
mm8.click();
assert.strictEqual(sent.at(-1), 'choose-data-mm8');
window.Atlas.receive(state({mm8Available: true, data: {...titles, mm8: true}}));
assert.strictEqual(mm8.disabled, false);
assert.strictEqual(mm8.hidden, false);
assert.strictEqual(mm8Note.hidden, false);
assert.strictEqual(mm8.textContent, 'Play MM8');
assert.strictEqual(document.getElementById('mm8-engine').textContent, '0.3');
assert.strictEqual(document.getElementById('mm8-data').textContent, 'Ready'); // It said Core files extracted where MM6 and MM7 say Ready.
assert.doesNotMatch(html, /Saving and loading are unavailable|no saving or loading|session-only until MM8 supports saving/);
assert.strictEqual(mm8Note.textContent, 'Uses its own MM8 profile and local data.');
mm8.click();
assert.strictEqual(sent.at(-1), 'play-mm8');

// A running MM8 campaign makes Atlas busy.
for (const runningBuild of ['mm6', 'mm7', 'mm8', 'openenroth']) {
  window.Atlas.receive(state({mm6Available: true, mm8Available: true, upstreamAvailable: true,
    data: {...titles, mm6: true, mm8: true}, running: true, runningBuild}));
  for (const id of ['play-mm6', 'play-mm7', 'play-mm8']) {
    assert.strictEqual(document.getElementById(id).disabled, true, `${id} during ${runningBuild}`);
  }
  assert.strictEqual(document.getElementById('record-diagnostics-toggle').disabled, true);
  if (runningBuild === 'mm8') {
    assert.strictEqual(mm8.textContent, 'MM8 is running');
    assert.strictEqual(document.getElementById('play-mm7').textContent, 'MM8 is running');
    assert.strictEqual(mm8Note.textContent, 'Uses its own MM8 profile and local data.');
  }
}
window.Atlas.receive(state({mm8Available: true, data: {...titles, mm8: true}, recordingFinalizing: true}));
assert.strictEqual(mm8.disabled, true);
window.Atlas.receive(state({mm8Available: true, data: {...titles, mm8: true}, recordVideo: true, recordDiagnostics: true}));
assert.strictEqual(mm8.disabled, false);
assert.strictEqual(mm8Note.textContent, 'Uses its own MM8 profile and local data.');
console.log('MM8 campaign availability, persistent-profile notice and busy-state checks passed');

// MM8 mod choices have independent controls. Horseshoes default on when no choice was saved.
window.Atlas.receive(state({}));
assert.strictEqual(document.getElementById('mm8-horseshoe-choice-toggle').textContent, 'Turn off');
assert.strictEqual(document.getElementById('mm8-vendor-refresh-toggle').textContent, 'Turn on');
document.getElementById('mm8-horseshoe-choice-toggle').click();
assert.strictEqual(sent.at(-1), 'mm8-horseshoe-choice-off');
window.Atlas.receive(state({mm8HorseshoeSkillPoints: false, mm8VendorRefreshOnEntry: true}));
document.getElementById('mm8-horseshoe-choice-toggle').click();
assert.strictEqual(sent.at(-1), 'mm8-horseshoe-choice-on');
document.getElementById('mm8-vendor-refresh-toggle').click();
assert.strictEqual(sent.at(-1), 'mm8-vendor-refresh-off');
window.Atlas.receive(state({mm8VendorRefreshOnEntry: false, vendorRefreshOnEntry: true, mm6VendorRefreshOnEntry: true}));
document.getElementById('mm8-vendor-refresh-toggle').click();
assert.strictEqual(sent.at(-1), 'mm8-vendor-refresh-on');

// The indoor shot fix is off unless the player turns it on, and its row follows Fortune's Turn.
assert(html.indexOf('id="mm8-monsters-blocking-shots-toggle"') > html.indexOf('id="mm8-fortunes-turn-toggle"'));
window.Atlas.receive(state({}));
assert.strictEqual(document.getElementById('mm8-monsters-blocking-shots-toggle').textContent, 'Turn on');
assert.match(document.getElementById('mm8-monsters-blocking-shots-status').textContent, /^Off/);
document.getElementById('mm8-monsters-blocking-shots-toggle').click();
assert.strictEqual(sent.at(-1), 'mm8-monsters-blocking-shots-on');
window.Atlas.receive(state({mm8MonstersBlockingShots: true}));
assert.match(document.getElementById('mm8-monsters-blocking-shots-status').textContent, /^On/);
document.getElementById('mm8-monsters-blocking-shots-toggle').click();
assert.strictEqual(sent.at(-1), 'mm8-monsters-blocking-shots-off');

window.Atlas.receive(state({}));
assert.strictEqual(document.getElementById('mm8-enhanced-minotaur-toggle').textContent, 'Turn on');
document.getElementById('mm8-enhanced-minotaur-toggle').click();
assert.strictEqual(sent.at(-1), 'mm8-enhanced-minotaur-on');
window.Atlas.receive(state({mm8EnhancedMinotaur: true}));
document.getElementById('mm8-enhanced-minotaur-toggle').click();
assert.strictEqual(sent.at(-1), 'mm8-enhanced-minotaur-off');

window.Atlas.receive(state({}));
assert.strictEqual(document.getElementById('mm8-minotaur-default-status').textContent, 'Light');
document.getElementById('mm8-minotaur-default-toggle').click();
assert.strictEqual(sent.at(-1), 'mm8-minotaur-default-dark');
window.Atlas.receive(state({mm8MinotaurDefaultDark: true}));
assert.strictEqual(document.getElementById('mm8-minotaur-default-status').textContent, 'Dark');
document.getElementById('mm8-minotaur-default-toggle').click();
assert.strictEqual(sent.at(-1), 'mm8-minotaur-default-light');

for (const feature of ['all-artifacts', 'storage']) {
  const key = feature === 'storage' ? 'mm8Storage' : 'mm8AllArtifacts';
  window.Atlas.receive(state({[key]: false}));
  document.getElementById(`mm8-${feature}-toggle`).click();
  assert.strictEqual(sent.at(-1), `mm8-${feature}-on`);
  window.Atlas.receive(state({[key]: true}));
  document.getElementById(`mm8-${feature}-toggle`).click();
  assert.strictEqual(sent.at(-1), `mm8-${feature}-off`);
}

window.Atlas.receive(state({mm8DragoonClass: false}));
document.getElementById('mm8-dragoon-toggle').click();
assert.strictEqual(sent.at(-1), 'mm8-dragoon-on');
window.Atlas.receive(state({mm8DragoonClass: true}));
document.getElementById('mm8-dragoon-toggle').click();
assert.strictEqual(sent.at(-1), 'mm8-dragoon-off');

for (const [feature,key] of [['private-portraits','mm8PrivatePortraits'],['armor-overrides','mm8ArmorOverrides']]) {
  window.Atlas.receive(state({[key]: false}));
  document.getElementById(`mm8-${feature}-toggle`).click();
  assert.strictEqual(sent.at(-1), `mm8-${feature}-on`);
  window.Atlas.receive(state({[key]: true}));
  document.getElementById(`mm8-${feature}-toggle`).click();
  assert.strictEqual(sent.at(-1), `mm8-${feature}-off`);
}
window.Atlas.receive(state({mm8PrivateAssetsStatus:'Local files: missing. Last MM8 run: armor file ignored; native values kept.'}));
assert.match(document.getElementById('mm8-private-assets-status').textContent, /native values kept/);
document.getElementById('open-mm8-mods').click();
assert.strictEqual(sent.at(-1), 'open-mm8-mods');

for (const [title, size, value, enabled] of [['mm6', 4, 12.5, false], ['mm7', 4, 12.5, true], ['mm8', 1, 15, true]]) {
  window.Atlas.receive(state({}));
  const id = title + '-creation-budget';
  const slider = document.getElementById(id);
  assert.strictEqual(slider.value, value);
  assert.strictEqual(slider.min, 10);
  assert.strictEqual(slider.max, 200);
  assert.strictEqual(slider.step, 1 / size);
  assert.strictEqual(slider.disabled, !enabled);
  const toggle = document.getElementById(id + '-toggle');
  toggle.click();
  assert.strictEqual(sent.pop(), 'creation-budget:' + title + ':' + (enabled ? 'off' : 'on'));
  if (!enabled) continue;
  slider.value = 200;
  slider.listeners.input();
  assert.strictEqual(document.getElementById(id + '-value').textContent, size === 4 ? '200 · 800 shared' : '200');
  slider.listeners.change();
  assert.strictEqual(sent.pop(), 'creation-budget:' + title + ':' + 200 * size);
}

// Horseshoe choices default on and remain independent of MM7 Private mods.
for (const title of ['mm6', 'mm7']) {
  window.Atlas.receive(state({modsEnabled: false}));
  const toggle = document.getElementById(title+'-horseshoe-toggle');
  assert.strictEqual(toggle.textContent, 'Turn off');
  toggle.click();
  assert.strictEqual(sent.at(-1), title+'-horseshoe-off');
  window.Atlas.receive(state({[title+'HorseshoeSkillPoints']: false}));
  assert.strictEqual(toggle.textContent, 'Turn on');
  toggle.click();
  assert.strictEqual(sent.at(-1), title+'-horseshoe-on');
}
