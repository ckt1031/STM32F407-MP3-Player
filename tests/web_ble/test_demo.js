'use strict';
const assert = require('node:assert/strict');
const fs = require('node:fs');
const vm = require('node:vm');

class Element {
  constructor(id = '') { this.id = id; this.disabled = false; this.dataset = {}; this.value = '0'; }
}
const ids = ['connect', 'disconnect', 'connection', 'message', 'controls', 'track', 'playback',
  'volume', 'volume-value', 'speed', 'filter', 'bass', 'bass-value', 'mid', 'mid-value', 'treble', 'treble-value'];
const elements = Object.fromEntries(ids.map(id => [id, new Element(id)]));
const buttons = [1, 2, 3, 4].map(opcode => Object.assign(new Element(), {dataset: {command: String(opcode)}}));
const listeners = {};
const writes = [];
let failWrite = false;
let timers = new Map(), nextTimer = 1;
const currentTrack = () => new DataView(Uint8Array.from([1, 83, 111, 110, 103]).buffer);
const chars = {
  'c6ce06bb-6d21-4e13-9e1e-d91e1572b8a7': {
    async writeValueWithResponse(value) { if (failWrite) throw new Error('write failed'); writes.push([...value]); }
  },
  '2475b3ef-ed40-40eb-8bb5-74779352d3ea': {
    addEventListener(name, fn) { listeners.status = fn; }, async startNotifications() {},
    async readValue() { return new DataView(Uint8Array.from([0, 50, 0, 0, 0, 0, 2]).buffer); }
  },
  'aa25c6b1-07d8-4158-872e-7c27a0f29cea': { async readValue() { return currentTrack(); } },
  '969a195c-e8a0-4f29-9c39-217f466b8d08': {
    addEventListener(name, fn) { listeners.track = fn; }, async startNotifications() {}
  }
};
const service = { async getCharacteristic(uuid) { return chars[uuid]; } };
const device = {
  name: 'ELEC3300 Music 32',
  addEventListener(name, fn) { listeners.disconnect = fn; },
  gatt: { connected: true, async connect() { return { async getPrimaryService() { return service; } }; },
    disconnect() { this.connected = false; listeners.disconnect(); } }
};
const context = vm.createContext({
  document: {
    getElementById(id) { return elements[id]; },
    querySelector(selector) { return buttons.find(button => selector.includes(`"${button.dataset.command}"`)); },
    querySelectorAll() { return buttons; }
  },
  navigator: { bluetooth: { async requestDevice() { return device; } } },
  Uint8Array, TextDecoder, Promise,
  setTimeout(fn) { const id = nextTimer++; timers.set(id, fn); return id; },
  clearTimeout(id) { timers.delete(id); }
});
const html = fs.readFileSync(process.argv[2], 'utf8');
vm.runInContext(html.match(/<script>([\s\S]*?)<\/script>/)[1], context);
const flush = () => new Promise(resolve => setImmediate(resolve));
const previous = buttons[2], next = buttons[3];
(async () => {
  await elements.connect.onclick();
  assert(elements.speed.value === 2, 'status sets playback speed');
  elements.speed.value = '0';
  elements.speed.onchange(); await flush();
  assert.deepEqual(writes, [[0x13, 0]], 'speed selector sends selected value');
  elements.speed.value = '3';
  elements.speed.onchange(); await flush();
  assert.deepEqual(writes, [[0x13, 0], [0x13, 3]],
                   'half speed selector sends appended wire value');
  previous.onclick(); previous.onclick(); next.onclick();
  assert(previous.disabled && next.disabled);
  await flush();
  assert.deepEqual(writes, [[0x13, 0], [0x13, 3], [3]],
                   'rapid clicks issue only one write');
  listeners.track(); await flush();
  assert(!previous.disabled && !next.disabled, 'track update unlocks controls');
  next.onclick(); await flush();
  assert.deepEqual(writes, [[0x13, 0], [0x13, 3], [3], [4]]);
  [...timers.values()][0]();
  assert(!next.disabled && elements.message.textContent.includes('No track update'));
  failWrite = true; previous.onclick(); await flush();
  assert(!previous.disabled && elements.message.textContent.includes('write failed'));
  failWrite = false; previous.onclick(); await flush();
  device.gatt.disconnect();
  assert(!previous.disabled && elements.controls.disabled && timers.size === 0);
  console.log('Web BLE skip pacing tests passed');
})().catch(error => { console.error(error); process.exitCode = 1; });
