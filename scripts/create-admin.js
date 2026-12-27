require('dotenv').config();
const mongoose = require('mongoose');
const { loadEnvironment } = require('../src/config/environment');
const { createInitialAdmin } = require('../src/services/bootstrap-admin');

async function main() {
  const config = loadEnvironment();
  const { ADMIN_NAME, ADMIN_SURNAME, ADMIN_EMAIL, ADMIN_PASSWORD } = process.env;
  await mongoose.connect(config.mongoUri, { serverSelectionTimeoutMS: 10000 });
  try {
    await createInitialAdmin({
      name: ADMIN_NAME,
      surname: ADMIN_SURNAME,
      email: ADMIN_EMAIL,
      password: ADMIN_PASSWORD
    });
    console.log('Početni administratorski račun uspješno je kreiran.');
  } finally {
    await mongoose.disconnect();
  }
}

main().catch((error) => {
  const known = [
    'Provjerite ime, prezime, e-adresu i lozinku (najmanje 12 znakova i najviše 72 bajta).',
    'Početni administratorski račun već je kreiran ili je njegovo kreiranje u tijeku.',
    'Administratorski račun već postoji.'
  ];
  console.error(known.includes(error.message) ? error.message : 'Kreiranje administratora nije uspjelo. Provjerite konfiguraciju i vezu s bazom.');
  process.exitCode = 1;
});
