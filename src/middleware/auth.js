const authService = require('../services/auth');
const cookie = require('cookie');

const COOKIE_NAME = 'smartstick_session';
const USER_COOKIE_NAME = 'smartstick_user_session';
const cookieOptions = () => ({
  httpOnly: true,
  sameSite: 'strict',
  secure: process.env.NODE_ENV === 'production',
  path: '/'
});

function requireBrowserRequest(req, res, next) {
  if (req.get('X-SmartStick-Request') !== '1') {
    return res.status(403).json({ poruka: 'Zahtjev nije dopušten.' });
  }
  next();
}

async function readAuthentication(req, cookieName = req.get('X-SmartStick-Context') === 'user' ? USER_COOKIE_NAME : COOKIE_NAME) {
  const authorization = req.get('Authorization');
  const bearer = authorization && /^Bearer ([A-Za-z0-9_-]{43})$/.exec(authorization);
  if (authorization && !bearer) return null;
  const token = bearer ? bearer[1] : cookie.parse(req.headers.cookie || '')[cookieName];
  if (typeof token !== 'string' || !/^[A-Za-z0-9_-]{43}$/.test(token)) return null;
  const authentication = await authService.authenticate(token);
  if (!authentication) return null;
  return { ...authentication, viaCookie: !bearer, cookieName };
}

async function requireAuth(req, res, next) {
  res.set('Cache-Control', 'no-store');
  const authentication = await readAuthentication(req);
  if (!authentication) return res.status(401).json({ poruka: 'Prijava je istekla ili nije valjana.' });
  req.user = authentication.user;
  req.session = authentication.session;
  req.sessionCookieName = authentication.cookieName;
  if (authentication.viaCookie && !['GET', 'HEAD', 'OPTIONS'].includes(req.method)) {
    return requireBrowserRequest(req, res, next);
  }
  next();
}

async function requireAdminPage(req, res, next) {
  res.set('Cache-Control', 'no-store');
  const authentication = await readAuthentication(req, COOKIE_NAME);
  if (!authentication) return res.redirect('/admin/prijava');
  if (authentication.user.role !== 'admin') return res.status(403).send('Nemate pristup administratorskom sučelju.');
  next();
}

async function requireUserPage(req, res, next) {
  res.set('Cache-Control', 'no-store');
  const authentication = await readAuthentication(req, USER_COOKIE_NAME);
  if (!authentication) return res.redirect('/user/prijava');
  if (authentication.user.role !== 'user') return res.status(403).send('Nemate pristup korisničkom sučelju.');
  next();
}

function requireRole(role) {
  return (req, res, next) => {
    if (req.user.role !== role) return res.status(403).json({ poruka: 'Nemate dopuštenje za ovu radnju.' });
    next();
  };
}

module.exports = { COOKIE_NAME, USER_COOKIE_NAME, cookieOptions, requireAdminPage, requireAuth, requireBrowserRequest, requireRole, requireUserPage };
