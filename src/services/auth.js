const bcrypt = require('bcrypt');
const { createHash, randomBytes } = require('node:crypto');
const User = require('../models/user');
const Session = require('../models/session');

const SESSION_DURATION_MS = 8 * 60 * 60 * 1000;
const dummyHash = bcrypt.hashSync(randomBytes(32).toString('hex'), 12);

function hashToken(token) {
  return createHash('sha256').update(token).digest('hex');
}

function publicUser(user) {
  return {
    id: user.id,
    name: user.name,
    surname: user.surname,
    email: user.email,
    role: user.role,
    phone: user.phone,
    notificationSettings: user.notificationSettings,
    isActive: user.isActive
  };
}

async function login(email, password, { requiredRole } = {}) {
  const user = await User.findOne({ email }).select('+passwordHash');
  const passwordMatches = await bcrypt.compare(password, user?.passwordHash || dummyHash);
  if (!user || !passwordMatches || !user.isActive || (requiredRole && user.role !== requiredRole)) return null;

  const token = randomBytes(32).toString('base64url');
  const expiresAt = new Date(Date.now() + SESSION_DURATION_MS);
  await Session.create({ tokenHash: hashToken(token), userId: user._id, expiresAt });
  return { token, expiresAt, user: publicUser(user) };
}

async function authenticate(token) {
  const session = await Session.findOne({
    tokenHash: hashToken(token),
    expiresAt: { $gt: new Date() }
  });
  if (!session) return null;
  const user = await User.findById(session.userId);
  if (!user || !user.isActive) return null;
  return { user, session };
}

async function logout(session) {
  await Session.deleteOne({ _id: session._id });
}

module.exports = { authenticate, login, logout, publicUser };
