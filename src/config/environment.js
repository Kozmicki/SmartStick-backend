class ConfigurationError extends Error {}

function loadEnvironment(env = process.env) {
  const mongoUri = env.MONGODB_URI?.trim();
  if (!mongoUri || !/^mongodb(\+srv)?:\/\//.test(mongoUri)) {
    throw new ConfigurationError('MONGODB_URI mora sadržavati MongoDB adresu.');
  }

  const portValue = env.PORT || '3000';
  if (!/^\d+$/.test(portValue) || Number(portValue) < 1 || Number(portValue) > 65535) {
    throw new ConfigurationError('PORT mora biti cijeli broj između 1 i 65535.');
  }

  const nodeEnv = env.NODE_ENV || 'development';
  if (!['development', 'test', 'production'].includes(nodeEnv)) {
    throw new ConfigurationError('NODE_ENV mora biti development, test ili production.');
  }

  return {
    port: Number(portValue),
    host: env.HOST?.trim() || '0.0.0.0',
    nodeEnv,
    mongoUri
  };
}

module.exports = { ConfigurationError, loadEnvironment };
