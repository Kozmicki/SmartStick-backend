const express = require('express');
const bcrypt = require('bcrypt');
const User = require('../models/user');
const { publicUser } = require('../services/auth');
const { requireAuth, requireRole } = require('../middleware/auth');
const { validEmail, validPassword } = require('../utils/validation');
const { pageNumber, validId, validText } = require('../utils/inputs');

const router = express.Router();

router.get('/', requireAuth, requireRole('admin'), async (req, res) => {
  const page = pageNumber(req.query.page);
  if (!page) {
    return res.status(400).json({ poruka: 'Broj stranice mora biti cijeli broj od 1 do 9999.' });
  }
  const users = await User.find().sort({ createdAt: -1, _id: -1 }).skip((page - 1) * 50).limit(51);
  res.json({ users: users.slice(0, 50).map(publicUser), page, hasMore: users.length > 50 });
});

router.post('/', requireAuth, requireRole('admin'), async (req, res) => {
  const { name, surname, email, password } = req.body || {};
  const normalizedEmail = typeof email === 'string' ? email.trim().toLowerCase() : '';
  if (!validText(name) || !validText(surname) || !validEmail(normalizedEmail) || !validPassword(password)) {
    return res.status(400).json({ poruka: 'Provjerite ime, prezime, e-adresu i lozinku.' });
  }
  const passwordHash = await bcrypt.hash(password, 12);
  const user = await User.create({ name, surname, email: normalizedEmail, passwordHash, role: 'user' });
  res.status(201).json({ user: publicUser(user) });
});

router.patch('/:id', requireAuth, requireRole('admin'), async (req, res) => {
  if (!validId(req.params.id)) return res.status(400).json({ poruka: 'Identifikator korisnika nije valjan.' });
  const body = req.body;
  if (!body || typeof body !== 'object' || Array.isArray(body) || !Object.keys(body).length ||
      Object.keys(body).some((key) => !['name', 'surname', 'email', 'phone', 'isActive'].includes(key)) ||
      (body.name !== undefined && !validText(body.name)) ||
      (body.surname !== undefined && !validText(body.surname)) ||
      (body.email !== undefined && (typeof body.email !== 'string' || !validEmail(body.email.trim().toLowerCase()))) ||
      (body.phone !== undefined && (typeof body.phone !== 'string' || body.phone.trim().length > 30)) ||
      (body.isActive !== undefined && typeof body.isActive !== 'boolean')) {
    return res.status(400).json({ poruka: 'Unesite valjane podatke korisnika.' });
  }
  const updates = { ...body };
  if (updates.email !== undefined) updates.email = updates.email.trim().toLowerCase();
  const user = await User.findOneAndUpdate(
    { _id: req.params.id, role: 'user' }, updates,
    { returnDocument: 'after', runValidators: true }
  );
  if (!user) return res.status(404).json({ poruka: 'Korisnički račun nije pronađen.' });
  res.json({ user: publicUser(user) });
});

module.exports = router;
