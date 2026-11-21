'use strict';

const assert = require('node:assert/strict');
const { readFileSync } = require('node:fs');
const { join } = require('node:path');
const test = require('node:test');
const vm = require('node:vm');

const html = readFileSync(join(__dirname, '../../demo.html'), 'utf8');
const script = new vm.Script(html.match(/<script>([\s\S]*?)<\/script>/)[1]);
const flush = () => new Promise(resolve => setImmediate(resolve));
const packet = bytes => new DataView(Uint8Array.from(bytes).buffer);
const ids = [
  'connect', 'disconnect', 'connection', 'message', 'controls', 'track',
  'playback', 'volume', 'volume-value', 'speed', 'filter', 'bass',
  'bass-value', 'mid', 'mid-value', 'treble', 'treble-value'
];

async function connectPlayer() {
  const elements = Object.fromEntries(ids.map(id => [id, { value: '0' }]));
  const buttons = [1, 2, 3, 4].map(opcode => ({
    disabled: false, dataset: { command: String(opcode) }
  }));
  const listeners = {};
  const writes = [];
  const timers = new Map();
  let writeError, trackError;
  let nextTimer = 1;
  let trackValue = packet([1, 83, 111, 110, 103]);
  const chars = {
    'c6ce06bb-6d21-4e13-9e1e-d91e1572b8a7': {
      async writeValueWithResponse(value) {
        if (writeError) throw writeError;
        writes.push([...value]);
      }
    },
    '2475b3ef-ed40-40eb-8bb5-74779352d3ea': {
      addEventListener(name, fn) { listeners.status = fn; },
      async startNotifications() {},
      async readValue() { return packet([0, 50, 0, 0, 0, 0, 2]); }
    },
    'aa25c6b1-07d8-4158-872e-7c27a0f29cea': {
      async readValue() {
        if (trackError) throw trackError;
        return trackValue;
      }
    },
    '969a195c-e8a0-4f29-9c39-217f466b8d08': {
      addEventListener(name, fn) { listeners.track = fn; },
      async startNotifications() {}
    }
  };
  const service = { async getCharacteristic(uuid) { return chars[uuid]; } };
  const device = {
    name: 'ELEC3300 Music 32',
    addEventListener(name, fn) { listeners.disconnect = fn; },
    gatt: {
      connected: true,
      async connect() { return { async getPrimaryService() { return service; } }; },
      disconnect() { this.connected = false; listeners.disconnect(); }
    }
  };
  script.runInNewContext({
    document: {
      getElementById(id) { return elements[id]; },
      querySelector(selector) {
        return buttons.find(button => selector.includes(`"${button.dataset.command}"`));
      },
      querySelectorAll() { return buttons; }
    },
    navigator: { bluetooth: { async requestDevice() { return device; } } },
    Uint8Array, TextDecoder,
    setTimeout(fn) { const id = nextTimer++; timers.set(id, fn); return id; },
    clearTimeout(id) { timers.delete(id); }
  });

  await elements.connect.onclick();
  assert.equal(elements.controls.disabled, false);
  return {
    elements, previous: buttons[2], next: buttons[3], writes, timers, listeners,
    disconnect: () => device.gatt.disconnect(),
    failWrite: () => { writeError = new Error('write failed'); },
    failTrackRead: () => { trackError = new Error('track read failed'); },
    setTrack: value => { trackValue = value; }
  };
}

test('reads current speed and sends the selected wire value', async () => {
  const { elements, writes } = await connectPlayer();
  assert.equal(elements.speed.value, 2);
  elements.speed.value = '0';
  elements.speed.onchange();
  elements.speed.value = '3';
  elements.speed.onchange();
  await flush();
  assert.deepEqual(writes, [[0x13, 0], [0x13, 3]]);
});

test('serializes rapid skips until the track changes', async () => {
  const { previous, next, listeners, writes, timers } = await connectPlayer();
  previous.onclick();
  previous.onclick();
  next.onclick();
  assert.equal(previous.disabled, true);
  assert.equal(next.disabled, true);
  await flush();
  assert.deepEqual(writes, [[3]]);

  listeners.track();
  await flush();
  assert.equal(previous.disabled, false);
  assert.equal(next.disabled, false);
  assert.equal(timers.size, 0);
  next.onclick();
  await flush();
  assert.deepEqual(writes, [[3], [4]]);
});

test('skip timeout restores controls', async () => {
  const { next, timers, elements } = await connectPlayer();
  next.onclick();
  await flush();
  assert.equal(timers.size, 1);
  timers.values().next().value();
  assert.equal(next.disabled, false);
  assert.match(elements.message.textContent, /No track update/);
});

test('failed skip write or track read restores controls', async () => {
  const write = await connectPlayer();
  write.failWrite();
  write.previous.onclick();
  await flush();
  assert.equal(write.previous.disabled, false);
  assert.match(write.elements.message.textContent, /write failed/);

  const read = await connectPlayer();
  read.next.onclick();
  await flush();
  read.failTrackRead();
  read.listeners.track();
  await flush();
  assert.equal(read.next.disabled, false);
  assert.equal(read.timers.size, 0);
  assert.match(read.elements.message.textContent, /track read failed/);
});

test('disconnect clears pending skip and timer', async () => {
  const { previous, timers, elements, disconnect } = await connectPlayer();
  previous.onclick();
  await flush();
  assert.equal(timers.size, 1);
  disconnect();
  assert.equal(previous.disabled, false);
  assert.equal(elements.controls.disabled, true);
  assert.equal(timers.size, 0);
});

test('status and track parsing respect packet size and DataView offset', async () => {
  const { elements, listeners, setTrack } = await connectPlayer();
  listeners.status({ target: { value: packet([1, 99]) } });
  assert.match(elements.message.textContent, /Invalid player status/);
  assert.equal(elements.volume.value, 50);

  const bytes = Uint8Array.of(0xff, 1, 0xc3, 0xa9, 0xff);
  setTrack(new DataView(bytes.buffer, 1, 3));
  listeners.track();
  await flush();
  assert.equal(elements.track.textContent, 'é');

  setTrack(packet([0]));
  listeners.track();
  await flush();
  assert.equal(elements.track.textContent, 'No track selected');
});
