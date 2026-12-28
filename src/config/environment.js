class ConfigurationError extends Error {}

function integerSetting(env, name, fallback, min, max) {
  const value = env[name]?.trim() || String(fallback);
  if (!/^\d+$/.test(value) || Number(value) < min || Number(value) > max) {
    throw new ConfigurationError(`${name} mora biti cijeli broj između ${min} i ${max}.`);
  }
  return Number(value);
}

function loadEnvironment(env = process.env) {
  const mongoUri = env.MONGODB_URI?.trim();
  if (!mongoUri || !/^mongodb(\+srv)?:\/\//.test(mongoUri)) {
    throw new ConfigurationError('MONGODB_URI mora sadržavati MongoDB adresu.');
  }

  const portValue = env.PORT || '3000';
  if (!/^\d+$/.test(portValue) || Number(portValue) < 1 || Number(portValue) > 65535) {
    throw new ConfigurationError('PORT mora biti cijeli broj između 1 i 65535.');
  }
  const host = env.HOST?.trim() || '0.0.0.0';

  const nodeEnv = env.NODE_ENV || 'development';
  if (!['development', 'test', 'production'].includes(nodeEnv)) {
    throw new ConfigurationError('NODE_ENV mora biti development, test ili production.');
  }

  const trustProxyValue = env.TRUST_PROXY?.trim() || 'false';
  if (!['false', 'loopback'].includes(trustProxyValue)) {
    throw new ConfigurationError('TRUST_PROXY mora biti false ili loopback.');
  }
  if (trustProxyValue === 'loopback' && !['127.0.0.1', '::1', 'localhost'].includes(host)) {
    throw new ConfigurationError('TRUST_PROXY=loopback zahtijeva HOST na loopback adresi.');
  }

  const whisperEnabledValue = (env.WHISPER_ENABLED?.trim() || 'false').toLowerCase();
  if (!['true', 'false'].includes(whisperEnabledValue)) {
    throw new ConfigurationError('WHISPER_ENABLED mora biti true ili false.');
  }
  const whisperEnabled = whisperEnabledValue === 'true';
  const whisperModelPath = env.WHISPER_MODEL_PATH?.trim() || '';
  if (whisperEnabled && !whisperModelPath) {
    throw new ConfigurationError('WHISPER_MODEL_PATH je obavezan kada je Whisper.cpp uključen.');
  }
  const whisperLanguage = env.WHISPER_LANGUAGE?.trim() || 'hr';
  if (!/^(?:auto|[a-z]{2,3})$/.test(whisperLanguage)) {
    throw new ConfigurationError('WHISPER_LANGUAGE mora biti oznaka jezika ili auto.');
  }

  return {
    port: Number(portValue),
    host,
    nodeEnv,
    mongoUri,
    trustProxy: trustProxyValue === 'loopback' ? 'loopback' : false,
    whisper: {
      enabled: whisperEnabled,
      executable: env.WHISPER_CPP_PATH?.trim() || 'whisper-cli',
      modelPath: whisperModelPath,
      ffmpegPath: env.FFMPEG_PATH?.trim() || 'ffmpeg',
      language: whisperLanguage,
      threads: integerSetting(env, 'WHISPER_THREADS', 2, 1, 16),
      timeoutMs: integerSetting(env, 'WHISPER_TIMEOUT_MS', 120000, 1000, 300000),
      maxAudioBytes: integerSetting(env, 'WHISPER_MAX_AUDIO_BYTES', 25 * 1024 * 1024, 1024, 25 * 1024 * 1024)
    }
  };
}

module.exports = { ConfigurationError, loadEnvironment };
