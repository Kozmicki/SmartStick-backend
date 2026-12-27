const UserPersonAccess = require('../models/user-person-access');
const Consent = require('../models/consent');
const Person = require('../models/person');

async function permittedPersonIds(userId, permission) {
  const query = { userId, isActive: true, permissions: permission };
  const [accessIds, consentIds] = await Promise.all([
    UserPersonAccess.distinct('personId', query),
    Consent.distinct('personId', query)
  ]);
  return [...new Set([...accessIds, ...consentIds].map(String))];
}

async function canReadPerson(user, personId, permission) {
  if (user.role === 'admin') return true;
  const personExists = await Person.exists({ _id: personId, isActive: true });
  if (!personExists) return false;
  const query = { userId: user._id, personId, isActive: true, permissions: permission };
  const [access, consent] = await Promise.all([UserPersonAccess.exists(query), Consent.exists(query)]);
  return Boolean(access || consent);
}

module.exports = { canReadPerson, permittedPersonIds };
