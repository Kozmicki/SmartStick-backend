const { recordSystemActivity } = require('../services/system-activity');

const objectId = '[a-f0-9]{24}';
const rules = [
  ['POST', '/api/users', /^\/$/, 'user_created'],
  ['PATCH', '/api/users', new RegExp(`^/${objectId}$`, 'i'), 'user_updated'],
  ['POST', '/api/persons', /^\/$/, 'person_created'],
  ['PATCH', '/api/persons', new RegExp(`^/${objectId}$`, 'i'), 'person_updated'],
  ['POST', '/api/devices', /^\/$/, 'device_created'],
  ['PATCH', '/api/devices', new RegExp(`^/${objectId}$`, 'i'), 'device_updated'],
  ['PATCH', '/api/devices', new RegExp(`^/${objectId}/config$`, 'i'), 'device_config_updated'],
  ['PUT', '/api/devices', new RegExp(`^/${objectId}/person$`, 'i'), 'device_assignment_updated'],
  ['POST', '/api/devices', new RegExp(`^/${objectId}/rotate-token$`, 'i'), 'device_token_rotated'],
  ['POST', '/api/access', /^\/$/, 'access_created'],
  ['DELETE', '/api/access', new RegExp(`^/${objectId}$`, 'i'), 'access_revoked'],
  ['POST', '/api/consents', /^\/$/, 'consent_created'],
  ['DELETE', '/api/consents', new RegExp(`^/${objectId}$`, 'i'), 'consent_revoked']
];

function trackAdminActivity(req, res, next) {
  const rule = rules.find(([method, base, pattern]) =>
    req.method === method && req.baseUrl === base && pattern.test(req.path));
  if (rule) {
    res.on('finish', () => {
      if (res.statusCode >= 200 && res.statusCode < 300 && req.user?.role === 'admin') {
        recordSystemActivity(rule[3]);
      }
    });
  }
  next();
}

module.exports = { trackAdminActivity };
