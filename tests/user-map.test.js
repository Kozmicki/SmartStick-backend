const test = require('node:test');
const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');
const vm = require('node:vm');

test('karta prikazuje samo izračunatu geometriju bez ravnih spojnica', () => {
  const element = { addEventListener() {} };
  const document = { querySelector: () => element, addEventListener() {} };
  let drawn;
  const line = {
    addTo() { return this; },
    getBounds() { return {}; },
    setLatLngs(points) { drawn = points; }
  };
  const L = { polyline(points) { drawn = points; return line; } };
  const context = vm.createContext({
    document, L,
    fetch: async () => new Promise(() => {}),
    window: { addEventListener() {}, setInterval() {}, location: { hash: '' } }
  });
  vm.runInContext(fs.readFileSync(path.join(__dirname, '../src/public/user/user.js'), 'utf8'), context);
  vm.runInContext('mapInstance = { fitBounds() {} }', context);
  const session = {
    _id: 'ruta-1',
    origin: {
      point: { latitude: 42.999, longitude: 17 },
      timestamp: '2026-01-01T00:00:00.000Z',
      source: 'simulation'
    },
    destination: { point: { latitude: 43.002, longitude: 17.001 } },
    route: { points: [
      { latitude: 43, longitude: 17 },
      { latitude: 43.001, longitude: 17 },
      { latitude: 43.001, longitude: 17.001 }
    ] }
  };
  context.testSession = session;
  vm.runInContext('renderMapRoute(testSession, null)', context);
  assert.deepEqual(JSON.parse(JSON.stringify(drawn)), [
    [43, 17], [43.001, 17], [43.001, 17.001]
  ]);
  context.testLocation = {
    latitude: 43.0005, longitude: 17.0004,
    timestamp: '2026-01-01T00:00:01.000Z'
  };
  vm.runInContext('renderMapRoute(testSession, testLocation)', context);
  assert.ok(Math.abs(drawn[0][0] - 43.0005) < 1e-8);
  assert.equal(drawn[0][1], 17);
  assert.deepEqual(JSON.parse(JSON.stringify(drawn.slice(1))), [
    [43.001, 17], [43.001, 17.001]
  ]);
  assert.match(vm.runInContext('mapRouteNote', context), /kraj ne mora biti na adresi/);
});
