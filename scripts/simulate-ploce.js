require('dotenv').config();
const mongoose = require('mongoose');
mongoose.set('autoCreate', false);
mongoose.set('autoIndex', false);
const { loadEnvironment } = require('../src/config/environment');
const Device = require('../src/models/device');
const Person = require('../src/models/person');
const Location = require('../src/models/location');
const { validText } = require('../src/utils/inputs');

class SimulationError extends Error {}

async function simulate() {
  const deviceId = process.argv[2];
  if (process.argv.length !== 3 || !validText(deviceId) || process.env.POTVRDA_SIMULACIJE !== 'da') {
    throw new SimulationError('Potrebni su oznaka uređaja i POTVRDA_SIMULACIJE=da.');
  }
  const { mongoUri } = loadEnvironment();
  await mongoose.connect(mongoUri, { serverSelectionTimeoutMS: 10000 });
  const device = await Device.findOne({ deviceId, isActive: true }).select('_id assignedPersonId');
  if (!device?.assignedPersonId || !await Person.exists({ _id: device.assignedPersonId, isActive: true })) {
    throw new SimulationError('Aktivan uređaj povezan s aktivnom osobom nije pronađen.');
  }

  const start = { latitude: 43.0532730, longitude: 17.4366600 };
  const end = { latitude: 43.0560330, longitude: 17.4294560 };
  for (let i = 0; i <= 10; i++) {
    const [activeDevice, activePerson] = await Promise.all([
      Device.exists({ _id: device._id, assignedPersonId: device.assignedPersonId, isActive: true }),
      Person.exists({ _id: device.assignedPersonId, isActive: true })
    ]);
    if (!activeDevice || !activePerson) {
      throw new SimulationError('Simulacija je zaustavljena jer se promijenio uređaj ili povezana osoba.');
    }
    await Location.create({
      deviceId: device._id,
      personId: device.assignedPersonId,
      latitude: Number((start.latitude + (end.latitude - start.latitude) * i / 10).toFixed(7)),
      longitude: Number((start.longitude + (end.longitude - start.longitude) * i / 10).toFixed(7)),
      source: 'simulation',
      timestamp: new Date()
    });
    console.log(`Spremljena simulirana lokacija ${i + 1}/11.`);
    if (i < 10) await new Promise((resolve) => setTimeout(resolve, 30_000));
  }
}

simulate()
  .catch((error) => {
    const detail = error instanceof SimulationError ? error.message : `${error.name}${error.code ? ` (${error.code})` : ''}`;
    console.error(`Simulacija nije uspjela: ${detail}`);
    process.exitCode = 1;
  })
  .finally(() => mongoose.disconnect());
