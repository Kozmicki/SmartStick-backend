const bcrypt = require('bcrypt');
const mongoose = require('mongoose');
const User = require('../models/user');
const { validEmail, validPassword } = require('../utils/validation');

async function createInitialAdmin({ name, surname, email, password }) {
  const normalizedName = typeof name === 'string' ? name.trim() : '';
  const normalizedSurname = typeof surname === 'string' ? surname.trim() : '';
  const normalizedEmail = typeof email === 'string' ? email.trim().toLowerCase() : '';
  if (!normalizedName || normalizedName.length > 100 || !normalizedSurname ||
      normalizedSurname.length > 100 || !validEmail(normalizedEmail) || !validPassword(password)) {
    throw new Error('Provjerite ime, prezime, e-adresu i lozinku (najmanje 12 znakova i najviše 72 bajta).');
  }

  await User.init();
  const locks = mongoose.connection.collection('bootstrap_locks');
  try {
    await locks.insertOne({ _id: 'initial-admin', createdAt: new Date() });
  } catch (error) {
    if (error.code === 11000) throw new Error('Početni administratorski račun već je kreiran ili je njegovo kreiranje u tijeku.');
    throw error;
  }

  let created = false;
  try {
    if (await User.exists({ role: 'admin' })) {
      throw new Error('Administratorski račun već postoji.');
    }
    const passwordHash = await bcrypt.hash(password, 12);
    await User.create({ name: normalizedName, surname: normalizedSurname, email: normalizedEmail, passwordHash, role: 'admin' });
    created = true;
  } finally {
    if (!created) await locks.deleteOne({ _id: 'initial-admin' });
  }
}

module.exports = { createInitialAdmin };
