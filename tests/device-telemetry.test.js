const test = require('node:test');
const assert = require('node:assert/strict');
const { locationSourceFields, validLocation, validSensors } = require('../src/routes/device-telemetry');

test('telemetry distinguishes simulated GPS fixes from physical device fixes', () => {
  const baseFix = { latitude: 43.05, longitude: 17.43, accuracy: 5, speed: 15 };

  assert.equal(validLocation(baseFix), true);
  assert.deepEqual(locationSourceFields(baseFix), { source: 'device' });

  const simulatedFix = { ...baseFix, source: 'simulation' };
  assert.equal(validLocation(simulatedFix), true);
  assert.deepEqual(locationSourceFields(simulatedFix), {
    source: 'simulation',
    simulationKind: 'firmware_gps'
  });
  const progress = { simulationRouteId: '0123456789abcdef01234567', simulationRouteComplete: false };
  assert.equal(validLocation({ ...simulatedFix, ...progress }), true);
  assert.equal(validLocation({ ...baseFix, ...progress }), false);
  assert.equal(validLocation({ ...simulatedFix, simulationRouteId: progress.simulationRouteId }), false);
  assert.equal(validLocation({ ...simulatedFix, ...progress, simulationRouteComplete: 'true' }), false);
  assert.equal(validLocation({ ...simulatedFix, ...progress, simulationRouteId: 'pogrešno' }), false);

  assert.equal(validLocation({ ...baseFix, source: 'unknown' }), false);
  assert.equal(validLocation({ ...baseFix, source: null }), false);
});

test('senzorska telemetrija razlikuje simulirana očitanja i odbija nevaljan izvor', () => {
  const temperature = { type: 'battery_temperature', value: 28, unit: 'C' };
  assert.equal(validSensors([temperature]), true);
  assert.equal(validSensors([{ ...temperature, source: 'simulation' }]), true);
  assert.equal(validSensors([{ ...temperature, source: 'unknown' }]), false);
  assert.equal(validSensors([{ ...temperature, source: null }]), false);
});
