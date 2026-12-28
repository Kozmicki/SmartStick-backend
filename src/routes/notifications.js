const express = require('express');
const Notification = require('../models/notification');
const Person = require('../models/person');
const { requireAuth, requireRole } = require('../middleware/auth');
const { canReadPerson, permittedPersonIds } = require('../services/person-access');
const { pageNumber, validId } = require('../utils/inputs');

const router = express.Router();
router.use(requireAuth, requireRole('user'));

router.get('/', async (req, res) => {
  const page = pageNumber(req.query.page);
  if (!page) return res.status(400).json({ poruka: 'Broj stranice mora biti od 1 do 9999.' });
  const [personIds, notificationIds] = await Promise.all([
    permittedPersonIds(req.user._id, 'person:read'),
    permittedPersonIds(req.user._id, 'notification:read')
  ]);
  const permitted = new Set(notificationIds);
  const activeIds = await Person.distinct('_id', { _id: { $in: personIds.filter((id) => permitted.has(id)) }, isActive: true });
  const notifications = await Notification.find({ userId: req.user._id, personId: { $in: activeIds } })
    .select('-deviceId -sourceEventId').sort({ createdAt: -1, _id: -1 }).skip((page - 1) * 50).limit(51);
  res.json({ notifications: notifications.slice(0, 50), page, hasMore: notifications.length > 50 });
});

router.patch('/:id/read', async (req, res) => {
  if (!validId(req.params.id)) return res.status(400).json({ poruka: 'Identifikator obavijesti nije valjan.' });
  const notification = await Notification.findOne({ _id: req.params.id, userId: req.user._id }).select('-deviceId -sourceEventId');
  if (!notification) return res.status(404).json({ poruka: 'Obavijest nije pronađena.' });
  const [personAllowed, notificationAllowed] = await Promise.all([
    canReadPerson(req.user, notification.personId, 'person:read'),
    canReadPerson(req.user, notification.personId, 'notification:read')
  ]);
  if (!personAllowed || !notificationAllowed) return res.status(404).json({ poruka: 'Obavijest nije pronađena.' });
  notification.isRead = true;
  await notification.save();
  res.json({ notification });
});

module.exports = router;
