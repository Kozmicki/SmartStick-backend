const test = require('node:test');
const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');
const vm = require('node:vm');

test('prikazuje tražena senzorska stanja i upozorava da su simulirana', async () => {
  class Element {
    constructor() {
      this.children = [];
      this.textContent = '';
    }

    addEventListener() {}
    append(...children) { this.children.push(...children); }
    replaceChildren(...children) { this.children = children; }
  }
  const elements = new Map();
  const document = {
    querySelector(selector) {
      if (!elements.has(selector)) elements.set(selector, new Element());
      return elements.get(selector);
    },
    createElement() { return new Element(); },
    addEventListener() {}
  };
  const timestamp = '2026-01-01T00:00:00.000Z';
  const readings = [
    { type: 'gps_status', value: 1, source: 'simulation', timestamp },
    { type: 'battery_temperature', value: 28, unit: 'C', source: 'simulation', timestamp },
    { type: 'obstacle_status', value: 0, source: 'simulation', timestamp },
    { type: 'gps_status', value: 0, source: 'simulation', timestamp },
    { type: 'temperature', value: 22, unit: 'C', source: 'simulation', timestamp }
  ];
  const fetch = async (url) => {
    if (url === '/api/auth/me') return new Promise(() => {});
    let data;
    if (url.startsWith('/api/persons/')) data = { person: { name: 'Test', surname: 'Osoba' } };
    else if (url.startsWith('/api/devices?')) data = { devices: [{ status: 'online', batteryLevel: 80, batterySource: 'simulation' }] };
    else if (url.startsWith('/api/locations?')) data = { locations: [] };
    else if (url.startsWith('/api/sensors?')) data = { readings };
    else throw new Error('Neočekivan zahtjev u testu.');
    return { status: 200, ok: true, json: async () => data };
  };
  const context = vm.createContext({
    document, fetch,
    window: { addEventListener() {}, setInterval() {}, location: { hash: '' } }
  });
  const script = fs.readFileSync(path.join(__dirname, '../src/public/user/user.js'), 'utf8');
  vm.runInContext(script, context);
  await vm.runInContext("loadPerson('test', 0)", context);

  function text(element) {
    return [element.textContent, ...element.children.map(text)].join('\n');
  }
  const shown = text(elements.get('#person-details'));
  assert.match(shown, /GPS: aktivan \(SIMULACIJA\).*fizički GPS nije spojen/);
  assert.match(shown, /Temperatura baterije: 28 C \(SIMULACIJA\)/);
  assert.match(shown, /Prepreke: nema prijavljene prepreke \(SIMULACIJA\).*stvarne prepreke nisu provjerene/);
  assert.match(shown, /Baterija: 80% \(SIMULACIJA\)/);
  assert.doesNotMatch(shown, /temperature: 22/);
  assert.doesNotMatch(shown, /GPS: neaktivan/);
});
