const test = require('node:test');
const assert = require('node:assert/strict');
const { extractDestination } = require('../src/services/voice-commands');
const { validVoiceWav } = require('../src/routes/device-voice');

function makeWav(dataLength = 3200) {
  const audio = Buffer.alloc(44 + dataLength);
  audio.write('RIFF', 0);
  audio.writeUInt32LE(audio.length - 8, 4);
  audio.write('WAVEfmt ', 8);
  audio.writeUInt32LE(16, 16);
  audio.writeUInt16LE(1, 20);
  audio.writeUInt16LE(1, 22);
  audio.writeUInt32LE(16000, 24);
  audio.writeUInt32LE(32000, 28);
  audio.writeUInt16LE(2, 32);
  audio.writeUInt16LE(16, 34);
  audio.write('data', 36);
  audio.writeUInt32LE(dataLength, 40);
  return audio;
}

test('izdvaja odredište iz podržanih hrvatskih naredbi', () => {
  assert.equal(extractDestination('Odvedi me do Vladimira Nazora 43, Ploče!'), 'Vladimira Nazora 43, Ploče');
  assert.equal(extractDestination('Odvedime do autobusnog kolodvora.'), 'autobusnog kolodvora');
  assert.equal(extractDestination('ODVEDIME NA Dvoranu!'), 'Dvoranu');
  assert.equal(extractDestination('Želim ići na autobusni kolodvor.'), 'autobusni kolodvor');
  assert.equal(extractDestination('Postavi odredište na ljekarnu.'), 'ljekarnu');
  assert.equal(extractDestination('Molim te, odvedi me do Vladimira Nazora 43, Ploče.'), 'Vladimira Nazora 43, Ploče');
  assert.equal(extractDestination('MOLIM VAS MOŽETE LI ME ODVESTI DO Dvorane?'), 'Dvorane');
  assert.equal(extractDestination('Možeš li me odvesti na autobusni kolodvor?'), 'autobusni kolodvor');
  assert.equal(extractDestination('Molim, želim ići do ljekarne.'), 'ljekarne');
  assert.equal(extractDestination('Danas je lijepo vrijeme.'), null);
  assert.equal(extractDestination('Molim te, nemoj me odvesti do dvorane.'), null);
  assert.equal(extractDestination('Ne možeš li me odvesti do dvorane?'), null);
  assert.equal(extractDestination('Možeš li me odvesti do?'), null);
  assert.equal(extractDestination('Odvedimen do dvorane.'), null);
  assert.equal(extractDestination('Odvedime do.'), null);
  assert.equal(extractDestination(`odvedi me do ${'x'.repeat(201)}`), null);
});

test('prihvaća samo ograničeni mono WAV PCM format', () => {
  const valid = makeWav();
  assert.equal(validVoiceWav(valid), true);
  assert.equal(validVoiceWav(Buffer.from('nije zvuk')), false);
  assert.equal(validVoiceWav(makeWav(3198)), false);
  assert.equal(validVoiceWav(makeWav(160002)), false);

  const stereo = makeWav();
  stereo.writeUInt16LE(2, 22);
  assert.equal(validVoiceWav(stereo), false);
});
