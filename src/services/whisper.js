const { spawn } = require('node:child_process');
const { constants } = require('node:fs');
const fs = require('node:fs/promises');
const os = require('node:os');
const path = require('node:path');

const MAX_AUDIO_DURATION_SECONDS = 300;
const MAX_NORMALIZED_AUDIO_BYTES = 16_000 * 2 * MAX_AUDIO_DURATION_SECONDS + 256;
const MAX_PROCESS_OUTPUT_BYTES = 256 * 1024;

class WhisperServiceError extends Error {
  constructor(message, code, cause) {
    super(message, { cause });
    this.name = 'WhisperServiceError';
    this.code = code;
  }
}

function runProcess(command, args, { input, timeoutMs, label }) {
  return new Promise((resolve, reject) => {
    let child;
    try {
      child = spawn(command, args, {
        shell: false,
        windowsHide: true,
        stdio: ['pipe', 'pipe', 'pipe'],
        env: {
          PATH: process.env.PATH || '',
          HOME: process.env.HOME || os.tmpdir(),
          TMPDIR: os.tmpdir()
        }
      });
    } catch (error) {
      reject(new WhisperServiceError(`Nije moguće pokrenuti ${label}.`, 'PROCESS_START_FAILED', error));
      return;
    }

    let settled = false;
    let stdoutBytes = 0;
    let stderrBytes = 0;
    const stdout = [];
    const timer = setTimeout(() => {
      finish(new WhisperServiceError(`${label} je prekoračio dopušteno vrijeme obrade.`, 'PROCESS_TIMEOUT'));
    }, timeoutMs);

    function finish(error, result) {
      if (settled) return;
      settled = true;
      clearTimeout(timer);
      if (error) {
        child.kill('SIGKILL');
        reject(error);
      } else {
        resolve(result);
      }
    }

    child.stdout.on('data', (chunk) => {
      stdoutBytes += chunk.length;
      if (stdoutBytes > MAX_PROCESS_OUTPUT_BYTES) {
        finish(new WhisperServiceError(`${label} je vratio prevelik izlaz.`, 'PROCESS_OUTPUT_TOO_LARGE'));
        return;
      }
      stdout.push(chunk);
    });
    child.stderr.on('data', (chunk) => {
      stderrBytes += chunk.length;
      if (stderrBytes > MAX_PROCESS_OUTPUT_BYTES) {
        finish(new WhisperServiceError(`${label} je vratio prevelik dijagnostički izlaz.`, 'PROCESS_OUTPUT_TOO_LARGE'));
      }
    });
    child.stdin.on('error', (error) => {
      if (error.code !== 'EPIPE') {
        finish(new WhisperServiceError(`${label} nije prihvatio zvučni ulaz.`, 'PROCESS_INPUT_FAILED', error));
      }
    });
    child.on('error', (error) => {
      finish(new WhisperServiceError(`Nije moguće pokrenuti ${label}.`, 'PROCESS_START_FAILED', error));
    });
    child.on('close', (code, signal) => {
      if (code !== 0) {
        finish(new WhisperServiceError(`${label} obrada nije uspjela (${code ?? signal}).`, 'PROCESS_FAILED'));
        return;
      }
      finish(null, Buffer.concat(stdout).toString('utf8'));
    });
    child.stdin.end(input);
  });
}

function createWhisperService(configuration) {
  const config = configuration || {};
  const enabled = config.enabled === true;

  async function transcribe(audio) {
    if (!enabled) throw new WhisperServiceError('Whisper.cpp nije uključen.', 'WHISPER_DISABLED');
    if (!Buffer.isBuffer(audio) || audio.length === 0 || audio.length > config.maxAudioBytes) {
      throw new WhisperServiceError('Zvučni zapis nije valjan ili premašuje dopuštenu veličinu.', 'INVALID_AUDIO');
    }
    if (typeof config.modelPath !== 'string' || !config.modelPath ||
        typeof config.executable !== 'string' || !config.executable ||
        typeof config.ffmpegPath !== 'string' || !config.ffmpegPath ||
        !/^(?:auto|[a-z]{2,3})$/.test(config.language || 'hr') ||
        !Number.isInteger(config.threads) || config.threads < 1 || config.threads > 16 ||
        !Number.isInteger(config.timeoutMs) || config.timeoutMs < 1000 || config.timeoutMs > 300000 ||
        !Number.isInteger(config.maxAudioBytes) || config.maxAudioBytes < 1024 || config.maxAudioBytes > 25 * 1024 * 1024) {
      throw new WhisperServiceError('Konfiguracija Whisper.cpp nije potpuna.', 'INVALID_CONFIGURATION');
    }
    try {
      await fs.access(config.modelPath, constants.R_OK);
    } catch (error) {
      throw new WhisperServiceError('Datoteka modela Whisper.cpp nije dostupna.', 'MODEL_NOT_AVAILABLE', error);
    }

    const directory = await fs.mkdtemp(path.join(os.tmpdir(), 'smartstick-whisper-'));
    const wavPath = path.join(directory, 'audio.wav');
    try {
      await runProcess(config.ffmpegPath, [
        '-hide_banner',
        '-loglevel', 'error',
        '-nostdin',
        '-protocol_whitelist', 'pipe',
        '-i', 'pipe:0',
        '-map', '0:a:0',
        '-vn',
        '-ac', '1',
        '-ar', '16000',
        '-c:a', 'pcm_s16le',
        '-t', String(MAX_AUDIO_DURATION_SECONDS + 0.01),
        '-y', wavPath
      ], { input: audio, timeoutMs: config.timeoutMs, label: 'FFmpeg' });

      let normalizedSize;
      try {
        normalizedSize = (await fs.stat(wavPath)).size;
      } catch (error) {
        throw new WhisperServiceError('FFmpeg nije izradio valjanu zvučnu datoteku.', 'AUDIO_CONVERSION_FAILED', error);
      }
      if (normalizedSize <= 44) {
        throw new WhisperServiceError('Zvučni zapis ne sadrži čitljiv audio zapis.', 'INVALID_AUDIO');
      }
      if (normalizedSize >= MAX_NORMALIZED_AUDIO_BYTES) {
        throw new WhisperServiceError('Zvučni zapis premašuje dopušteno trajanje od pet minuta.', 'AUDIO_TOO_LONG');
      }

      const output = await runProcess(config.executable, [
        '-m', config.modelPath,
        '-f', wavPath,
        '-l', config.language || 'hr',
        '-t', String(config.threads),
        '-nt'
      ], { timeoutMs: config.timeoutMs, label: 'Whisper.cpp' });
      return output.trim();
    } finally {
      await fs.rm(directory, { recursive: true, force: true });
    }
  }

  return Object.freeze({ enabled, transcribe });
}

module.exports = { createWhisperService, WhisperServiceError };
