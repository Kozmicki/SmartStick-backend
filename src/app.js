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

function createApp({ getDatabaseState = () => mongoose.connection.readyState } = {}) {
  const app = express();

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
  app.use('/api/users', userRoutes);
  app.use('/api/persons', personRoutes);
  app.use('/api/devices', deviceRoutes);
  app.use('/api/access', createGrantRouter(UserPersonAccess));
  app.use('/api/consents', createGrantRouter(Consent, { consent: true }));
  app.use('/api/admin', adminApi);
  app.use('/admin', adminPages);

  app.use((req, res) => {
    res.status(404).json({ poruka: 'Tražena adresa nije pronađena.' });
  });

  app.use(errorHandler);
  return app;
}

module.exports = { createApp };
