const express = require('express');
const Person = require('../models/person');
const { requireAuth, requireRole } = require('../middleware/auth');
const { canReadPerson, permittedPersonIds } = require('../services/person-access');
const { pageNumber, validId, validText } = require('../utils/inputs');

const router = express.Router();
router.use(requireAuth);

router.get('/', async (req, res) => {
  const page = pageNumber(req.query.page);
  if (!page) return res.status(400).json({ poruka: 'Broj stranice mora biti od 1 do 9999.' });
  const filter = req.user.role === 'admin'
    ? {}
    : { _id: { $in: await permittedPersonIds(req.user._id, 'person:read') }, isActive: true };
  const persons = await Person.find(filter).sort({ createdAt: -1, _id: -1 }).skip((page - 1) * 50).limit(51);
  res.json({ persons: persons.slice(0, 50), page, hasMore: persons.length > 50 });
});

router.get('/:id', async (req, res) => {
  if (!validId(req.params.id)) return res.status(400).json({ poruka: 'Identifikator osobe nije valjan.' });
  if (!await canReadPerson(req.user, req.params.id, 'person:read')) {
    return res.status(404).json({ poruka: 'Osoba nije pronađena.' });
  }
  const person = await Person.findById(req.params.id);
  if (!person) return res.status(404).json({ poruka: 'Osoba nije pronađena.' });
  res.json({ person });
});

router.post('/', requireRole('admin'), async (req, res) => {
  const { name, surname } = req.body || {};
  if (!validText(name) || !validText(surname)) {
    return res.status(400).json({ poruka: 'Unesite valjano ime i prezime.' });
  }
  const person = await Person.create({ name, surname });
  res.status(201).json({ person });
});

router.patch('/:id', requireRole('admin'), async (req, res) => {
  if (!validId(req.params.id)) return res.status(400).json({ poruka: 'Identifikator osobe nije valjan.' });
  const body = req.body;
  if (!body || typeof body !== 'object' || Array.isArray(body) || !Object.keys(body).length ||
      Object.keys(body).some((key) => !['name', 'surname', 'isActive'].includes(key)) ||
      (body.name !== undefined && !validText(body.name)) ||
      (body.surname !== undefined && !validText(body.surname)) ||
      (body.isActive !== undefined && typeof body.isActive !== 'boolean')) {
    return res.status(400).json({ poruka: 'Unesite valjane podatke osobe.' });
  }
  const person = await Person.findByIdAndUpdate(req.params.id, body, { returnDocument: 'after', runValidators: true });
  if (!person) return res.status(404).json({ poruka: 'Osoba nije pronađena.' });
  res.json({ person });
});

module.exports = router;
