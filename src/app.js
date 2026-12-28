const express = require('express');
const helmet = require('helmet');
const mongoose = require('mongoose');
const { errorHandler } = require('./middleware/error-handler');
const { createAuthRouter } = require('./routes/auth');
const userRoutes = require('./routes/users');
const personRoutes = require('./routes/persons');
const deviceRoutes = require('./routes/devices');
const { createGrantRouter } = require('./routes/grants');
const UserPersonAccess = require('./models/user-person-access');
const Consent = require('./models/consent');
const { adminPages, adminApi } = require('./routes/admin');
const locationRoutes = require('./routes/locations');
const notificationRoutes = require('./routes/notifications');
const { userPages } = require('./routes/user-pages');
const mapConfig = require('./routes/map-config');
const navigationRoutes = require('./routes/navigation');
const sensorRoutes = require('./routes/sensors');
const { createDeviceTelemetryRouter } = require('./routes/device-telemetry');
const { createDeviceVoiceRouter } = require('./routes/device-voice');
const { trackAdminActivity } = require('./middleware/admin-activity');

function createApp({
  getDatabaseState = () => mongoose.connection.readyState,
  realtime,
  whisper,
  trustProxy = false
} = {}) {
  const app = express();
  app.set('trust proxy', trustProxy);
  if (whisper) app.locals.whisper = whisper;

  app.disable('x-powered-by');
  app.use(helmet());
  app.use(express.json({ limit: '100kb' }));

  app.get('/api/health', (req, res) => {
    const connected = getDatabaseState() === 1;
    res.status(connected ? 200 : 503).json({
      status: connected ? 'ispravno' : 'nedostupno',
      baza: connected ? 'povezana' : 'nepovezana'
    });
  });

  app.use('/api/auth', createAuthRouter());
  app.use('/api/users', trackAdminActivity, userRoutes);
  app.use('/api/persons', trackAdminActivity, personRoutes);
  app.use('/api/devices', trackAdminActivity, deviceRoutes);
  app.use('/api/access', trackAdminActivity, createGrantRouter(UserPersonAccess));
  app.use('/api/consents', trackAdminActivity, createGrantRouter(Consent, { consent: true }));
  app.use('/api/locations', locationRoutes);
  app.use('/api/notifications', notificationRoutes);
  app.use('/api/map', mapConfig);
  app.use('/api/navigation', navigationRoutes);
  app.use('/api/sensors', sensorRoutes);
  app.use('/api/device', createDeviceVoiceRouter());
  app.use('/api/device', createDeviceTelemetryRouter(realtime));
  app.use('/api/admin', adminApi);
  app.use('/admin', adminPages);
  app.use('/user', userPages);

  app.use((req, res) => {
    res.status(404).json({ poruka: 'Tražena adresa nije pronađena.' });
  });

  app.use(errorHandler);
  return app;
}

module.exports = { createApp };
