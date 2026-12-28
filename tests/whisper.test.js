const test = require('node:test');
const assert = require('node:assert/strict');
const fs = require('node:fs/promises');
const os = require('node:os');
const path = require('node:path');
const { createWhisperService } = require('../src/services/whisper');

test('Whisper.cpp ostaje neaktivan dok nije uključen konfiguracijom', async () => {
  const service = createWhisperService({ enabled: false });
  assert.equal(service.enabled, false);
  await assert.rejects(service.transcribe(Buffer.from('zvuk')), { code: 'WHISPER_DISABLED' });
});

test('lokalno pretvara zvuk i briše privremeni WAV nakon transkripcije', async (t) => {
  const fixtureDirectory = await fs.mkdtemp(path.join(os.tmpdir(), 'smartstick whisper fixture-'));
  t.after(() => fs.rm(fixtureDirectory, { recursive: true, force: true }));
  const ffmpegPath = path.join(fixtureDirectory, 'fake ffmpeg');
  const whisperPath = path.join(fixtureDirectory, 'fake whisper');
  const modelPath = path.join(fixtureDirectory, 'model.bin');
  await fs.writeFile(modelPath, 'lokalni testni model');
  await fs.writeFile(ffmpegPath, `#!/usr/bin/env node
const fs = require('node:fs');
const args = process.argv.slice(2);
const expected = [
  ['-protocol_whitelist', 'pipe'],
  ['-ac', '1'],
  ['-ar', '16000'],
  ['-c:a', 'pcm_s16le']
];
if (expected.some(([key, value]) => args[args.indexOf(key) + 1] !== value)) process.exit(10);
const output = args.at(-1);
let inputSize = 0;
process.stdin.on('data', (chunk) => { inputSize += chunk.length; });
process.stdin.on('end', () => {
  if (!inputSize) process.exit(11);
  fs.writeFileSync(output, Buffer.alloc(16000));
});
`, { mode: 0o700 });
  await fs.writeFile(whisperPath, `#!/usr/bin/env node
const fs = require('node:fs');
const args = process.argv.slice(2);
const value = (key) => args[args.indexOf(key) + 1];
if (!fs.existsSync(value('-f')) || value('-m') !== ${JSON.stringify(modelPath)} ||
    value('-l') !== 'hr' || value('-t') !== '2' || !args.includes('-nt')) process.exit(12);
process.stdout.write('  prepoznati hrvatski govor  \\n');
`, { mode: 0o700 });

  const previous = (await fs.readdir(os.tmpdir())).filter((name) => name.startsWith('smartstick-whisper-')).sort();
  const service = createWhisperService({
    enabled: true,
    executable: whisperPath,
    modelPath,
    ffmpegPath,
    language: 'hr',
    threads: 2,
    timeoutMs: 5000,
    maxAudioBytes: 1024
  });
  assert.equal(await service.transcribe(Buffer.from('testni zvučni podaci')), 'prepoznati hrvatski govor');
  const after = (await fs.readdir(os.tmpdir())).filter((name) => name.startsWith('smartstick-whisper-')).sort();
  assert.deepEqual(after, previous);
});

test('odbacuje nevaljan ili prevelik audio i nedostupan model', async () => {
  const service = createWhisperService({
    enabled: true,
    executable: 'whisper-cli',
    modelPath: '/nepostojeca/putanja/model.bin',
    ffmpegPath: 'ffmpeg',
    language: 'hr',
    threads: 2,
    timeoutMs: 1000,
    maxAudioBytes: 1024
  });
  await assert.rejects(service.transcribe('nije buffer'), { code: 'INVALID_AUDIO' });
  await assert.rejects(service.transcribe(Buffer.alloc(1025)), { code: 'INVALID_AUDIO' });
  await assert.rejects(service.transcribe(Buffer.from('zvuk')), { code: 'MODEL_NOT_AVAILABLE' });
});
