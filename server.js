require('dotenv').config();
const mongoose = require('mongoose');
const { createServer } = require('node:http');
const { createApp } = require('./src/app');
const { ConfigurationError, loadEnvironment } = require('./src/config/environment');
const User = require('./src/models/user');
const Session = require('./src/models/session');
const Device = require('./src/models/device');
const UserPersonAccess = require('./src/models/user-person-access');
const Consent = require('./src/models/consent');
const Location = require('./src/models/location');
const Notification = require('./src/models/notification');
const { NavigationSession } = require('./src/models/navigation-session');
const SensorReading = require('./src/models/sensor-reading');
const { SystemActivity } = require('./src/models/system-activity');
const { createRealtime } = require('./src/services/realtime');
const { watchSimulatedLocations } = require('./src/services/simulated-location-events');
const { createWhisperService } = require('./src/services/whisper');

async function start() {
  const config = loadEnvironment();

  mongoose.connection.on('error', () => {
    console.error(JSON.stringify({ razina: 'pogreška', događaj: 'pogreška_baze' }));
  });
  await mongoose.connect(config.mongoUri, { serverSelectionTimeoutMS: 10000 });
  await Promise.all([User, Session, Device, UserPersonAccess, Consent, Location, Notification, NavigationSession, SensorReading, SystemActivity].map((model) => model.createIndexes()));
  console.log(JSON.stringify({ razina: 'info', događaj: 'baza_povezana' }));

  const realtime = createRealtime();
  const simulatedLocationStream = watchSimulatedLocations(Location, realtime);
  const whisper = createWhisperService(config.whisper);
  const server = createServer(createApp({ realtime, whisper, trustProxy: config.trustProxy }));
  realtime.attach(server);
  server.listen(config.port, config.host, () => {
    realtime.start();
    console.log(JSON.stringify({ razina: 'info', događaj: 'poslužitelj_pokrenut', port: config.port }));
  });

  server.on('error', async () => {
    console.error(JSON.stringify({ razina: 'pogreška', događaj: 'poslužitelj_nije_pokrenut' }));
    try {
      await mongoose.disconnect();
    } catch {
      console.error(JSON.stringify({ razina: 'pogreška', događaj: 'odspajanje_baze_nije_uspjelo' }));
    }
    process.exitCode = 1;
  });

  let stopping = false;
  async function stop() {
    if (stopping) return;
    stopping = true;
    Promise.all([realtime.close(), simulatedLocationStream.close()]).then(async () => {
      try {
        await mongoose.disconnect();
        console.log(JSON.stringify({ razina: 'info', događaj: 'poslužitelj_zaustavljen' }));
      } catch {
        console.error(JSON.stringify({ razina: 'pogreška', događaj: 'zaustavljanje_nije_uspjelo' }));
        process.exitCode = 1;
      }
    }).catch(() => {
      console.error(JSON.stringify({ razina: 'pogreška', događaj: 'zaustavljanje_nije_uspjelo' }));
      process.exitCode = 1;
    });
  }

  process.on('SIGINT', stop);
  process.on('SIGTERM', stop);
}

start().catch(async (error) => {
  console.error(JSON.stringify({
    razina: 'pogreška',
    događaj: 'pokretanje_nije_uspjelo',
    poruka: error instanceof ConfigurationError ? error.message : 'Povezivanje s bazom ili pokretanje nije uspjelo.'
  }));
  try {
    await mongoose.disconnect();
  } catch {
    console.error(JSON.stringify({ razina: 'pogreška', događaj: 'odspajanje_baze_nije_uspjelo' }));
  }
  process.exitCode = 1;
});
