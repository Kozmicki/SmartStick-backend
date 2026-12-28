const User = require('../models/user');
const UserPersonAccess = require('../models/user-person-access');
const Consent = require('../models/consent');

async function permittedAlertRecipients(
  personId,
  permissions = ['person:read', 'notification:read']
) {
  const authorizedIds = await Promise.all(permissions.map(async (permission) => {
    const query = { personId, isActive: true, permissions: permission };
    const [accessIds, consentIds] = await Promise.all([
      UserPersonAccess.distinct('userId', query),
      Consent.distinct('userId', query)
    ]);
    return new Set([...accessIds, ...consentIds].map(String));
  }));
  const userIds = [...authorizedIds[0]].filter((id) =>
    authorizedIds.every((authorized) => authorized.has(id))
  );
  return User.find({ _id: { $in: userIds }, role: 'user', isActive: true }).select('_id');
}

module.exports = { permittedAlertRecipients };
