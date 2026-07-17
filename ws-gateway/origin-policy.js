'use strict';

function parseAllowedOrigins(rawValue) {
  if (rawValue === undefined || rawValue.trim() === '') {
    return [];
  }

  const entries = rawValue.split(',').map((entry) => entry.trim());
  if (entries.some((entry) => entry === '')) {
    throw new Error('WS_ALLOWED_ORIGINS contains an empty origin');
  }

  const unique = new Set();
  for (const entry of entries) {
    if (entry === '*') {
      throw new Error('WS_ALLOWED_ORIGINS does not allow wildcard origins');
    }

    let parsed;
    try {
      parsed = new URL(entry);
    } catch {
      throw new Error(`WS_ALLOWED_ORIGINS contains an invalid origin: ${entry}`);
    }

    if ((parsed.protocol !== 'http:' && parsed.protocol !== 'https:') ||
        parsed.origin !== entry || parsed.username !== '' || parsed.password !== '') {
      throw new Error(`WS_ALLOWED_ORIGINS entry must be an exact HTTP(S) origin: ${entry}`);
    }

    unique.add(entry);
  }

  return Array.from(unique);
}

function isOriginAllowed(origin, allowedOrigins) {
  return typeof origin === 'string' && allowedOrigins.includes(origin);
}

module.exports = {
  isOriginAllowed,
  parseAllowedOrigins
};
