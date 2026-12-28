const express = require('express');
const { rateLimit } = require('express-rate-limit');
const authService = require('../services/auth');
const { COOKIE_NAME, USER_COOKIE_NAME, cookieOptions, requireAuth, requireBrowserRequest } = require('../middleware/auth');
const { validEmail } = require('../utils/validation');

function createAuthRouter() {
  const router = express.Router();
  const loginLimiter = rateLimit({
    windowMs: 15 * 60 * 1000,
    limit: 10,
    standardHeaders: 'draft-8',
    legacyHeaders: false,
    message: { poruka: 'Previše pokušaja prijave. Pokušajte ponovno kasnije.' }
  });

  async function handleLogin(req, res, browserRole) {
    res.set('Cache-Control', 'no-store');
    const { email, password } = req.body || {};
    const normalizedEmail = typeof email === 'string' ? email.trim().toLowerCase() : '';
    if (!validEmail(normalizedEmail) || typeof password !== 'string' ||
        password.length === 0 || Buffer.byteLength(password, 'utf8') > 72) {
      return res.status(400).json({ poruka: 'Unesite valjanu e-adresu i lozinku.' });
    }

    const result = await authService.login(normalizedEmail, password, browserRole ? { requiredRole: browserRole } : {});
    if (!result) return res.status(401).json({ poruka: 'E-adresa ili lozinka nisu ispravne.' });
    if (browserRole) {
      res.cookie(browserRole === 'admin' ? COOKIE_NAME : USER_COOKIE_NAME, result.token, { ...cookieOptions(), expires: result.expiresAt });
      return res.json({ user: result.user, expiresAt: result.expiresAt });
    }
    return res.json(result);
  }

  router.post('/login', loginLimiter, (req, res) => handleLogin(req, res));
  router.post('/web-login', loginLimiter, requireBrowserRequest, (req, res) => handleLogin(req, res, 'admin'));
  router.post('/user-web-login', loginLimiter, requireBrowserRequest, (req, res) => handleLogin(req, res, 'user'));

  router.post('/logout', requireAuth, async (req, res) => {
    await authService.logout(req.session);
    res.clearCookie(req.sessionCookieName, cookieOptions());
    res.json({ poruka: 'Uspješno ste se odjavili.' });
  });

  router.get('/me', requireAuth, (req, res) => {
    res.json({ user: authService.publicUser(req.user) });
  });

  return router;
}

module.exports = { createAuthRouter };
