const express = require('express');
const path = require('node:path');
const User = require('../models/user');
const Device = require('../models/device');
const Person = require('../models/person');
const { SystemActivity, RETENTION_SECONDS } = require('../models/system-activity');
const { requireAdminPage, requireAuth, requireRole } = require('../middleware/auth');
const { pageNumber } = require('../utils/inputs');

const pages = express.Router();
const api = express.Router();
const publicDir = path.join(__dirname, '../public/admin');

pages.get('/prijava', (req, res) => res.set('Cache-Control', 'no-store').sendFile(path.join(publicDir, 'login.html')));
pages.get('/assets/admin.css', (req, res) => res.sendFile(path.join(publicDir, 'admin.css')));
pages.get('/assets/login.js', (req, res) => res.sendFile(path.join(publicDir, 'login.js')));
pages.get('/', requireAdminPage, (req, res) => res.sendFile(path.join(publicDir, 'index.html')));
pages.get('/assets/admin.js', requireAdminPage, (req, res) => res.sendFile(path.join(publicDir, 'admin.js')));

api.get('/dashboard', requireAuth, requireRole('admin'), async (req, res) => {
  const [users, persons, devices, online, offline] = await Promise.all([
    User.countDocuments(),
    Person.countDocuments({ isActive: true }),
    Device.countDocuments(),
    Device.countDocuments({ isActive: true, status: 'online' }),
    Device.countDocuments({ isActive: true, status: 'offline' })
  ]);
  res.json({ users, persons, devices, online, offline });
});

api.get('/activity', requireAuth, requireRole('admin'), async (req, res) => {
  const page = pageNumber(req.query.page);
  if (!page) return res.status(400).json({ poruka: 'Unesite valjan broj stranice.' });
  const activities = await SystemActivity.find({
    createdAt: { $gte: new Date(Date.now() - RETENTION_SECONDS * 1000) }
  }).select('type deviceId createdAt').sort({ createdAt: -1, _id: -1 })
    .skip((page - 1) * 10).limit(11).lean();
  return res.json({ activities: activities.slice(0, 10), page, hasMore: activities.length > 10 });
});

module.exports = { adminPages: pages, adminApi: api };
