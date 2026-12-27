const express = require('express');
const User = require('../models/user');
const Person = require('../models/person');
const { requireAuth, requireRole } = require('../middleware/auth');
const { pageNumber, validId, validPermissions, validText } = require('../utils/inputs');

function createGrantRouter(Model, { consent = false } = {}) {
  const router = express.Router();
  router.use(requireAuth, requireRole('admin'));

  router.get('/', async (req, res) => {
    const page = pageNumber(req.query.page);
    if (!page) return res.status(400).json({ poruka: 'Broj stranice mora biti od 1 do 9999.' });
    const records = await Model.find().sort({ createdAt: -1, _id: -1 }).skip((page - 1) * 50).limit(51);
    res.json({ records: records.slice(0, 50), page, hasMore: records.length > 50 });
  });

  router.post('/', async (req, res) => {
    const { userId, personId, permissions, attested, notice, evidenceReference, consentedAt } = req.body || {};
    if (!validId(userId) || !validId(personId) || !validPermissions(permissions) || (consent && attested !== true)) {
      return res.status(400).json({ poruka: 'Provjerite korisnika, osobu, ovlasti i potvrdu privole.' });
    }
    let consentTime;
    if (consent) {
      consentTime = typeof consentedAt === 'string' ? new Date(consentedAt) : new Date(NaN);
      if (!validText(notice, 2000) || notice.trim().length < 10 || !validText(evidenceReference, 200) ||
          Number.isNaN(consentTime.getTime()) || consentTime.toISOString() !== consentedAt || consentTime.getTime() > Date.now()) {
        return res.status(400).json({ poruka: 'Unesite tekst privole, oznaku dokaza i valjano vrijeme davanja privole.' });
      }
    }
    const [user, person] = await Promise.all([
      User.exists({ _id: userId, role: 'user', isActive: true }),
      Person.exists({ _id: personId, isActive: true })
    ]);
    if (!user || !person) return res.status(404).json({ poruka: 'Aktivni korisnik ili osoba nisu pronađeni.' });
    const record = await Model.create({
      userId, personId, permissions, grantedBy: req.user._id,
      ...(consent ? { attested: true, notice, evidenceReference, consentedAt: consentTime } : {})
    });
    res.status(201).json({ record });
  });

  router.delete('/:id', async (req, res) => {
    if (!validId(req.params.id)) return res.status(400).json({ poruka: 'Identifikator zapisa nije valjan.' });
    const record = await Model.findOneAndUpdate(
      { _id: req.params.id, isActive: true },
      { isActive: false, revokedAt: new Date(), revokedBy: req.user._id },
      { returnDocument: 'after', runValidators: true }
    );
    if (!record) return res.status(404).json({ poruka: 'Aktivni zapis nije pronađen.' });
    res.json({ record });
  });

  return router;
}

module.exports = { createGrantRouter };
