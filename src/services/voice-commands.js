const destinationPatterns = [
  /^(?:odvedi\s*me|(?:vodi|usmjeri)\s+me)\s+(?:do|na)\s+(.+)$/iu,
  /^(?:navigiraj|usmjeri)(?:\s+me)?\s+(?:do|na)\s+(.+)$/iu,
  /^(?:želim\s+(?:ići|doći)|idi|kreni)\s+(?:do|na)\s+(.+)$/iu,
  /^(?:možeš|možete)\s+li\s+me\s+odvesti\s+(?:do|na)\s+(.+)$/iu,
  /^(?:postavi\s+odredište)\s+(?:na|je)\s+(.+)$/iu,
  /^odredište\s+(?:na|je)\s+(.+)$/iu
];

function extractDestination(transcript) {
  if (typeof transcript !== 'string') return null;
  const normalized = transcript.normalize('NFC').trim();
  if (!normalized || normalized.length > 500) return null;
  const command = normalized.replace(/^molim(?:\s+(?:te|vas))?,?\s+/iu, '');

  for (const pattern of destinationPatterns) {
    const match = pattern.exec(command);
    if (!match) continue;
    const destination = match[1].replace(/[,.!?;:]+$/u, '').trim();
    if (!destination || destination.length > 200 ||
        /[\u0000-\u001f\u007f]/u.test(destination)) return null;
    return destination;
  }
  return null;
}

module.exports = { extractDestination };
