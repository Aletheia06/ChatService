'use strict';

const path = require('node:path');

const { parseAllowedOrigins } = require('./origin-policy');

function integerFromEnv(name, fallback) {
  const value = process.env[name];
  if (value === undefined || value === '') {
    return fallback;
  }

  const parsed = Number.parseInt(value, 10);
  return Number.isFinite(parsed) && parsed > 0 ? parsed : fallback;
}

module.exports = {
  websocket: {
    host: process.env.WS_HOST || '127.0.0.1',
    port: integerFromEnv('WS_PORT', 9000),
    maxPayloadBytes: integerFromEnv('WS_MAX_PAYLOAD_BYTES', 64 * 1024),
    allowedOrigins: parseAllowedOrigins(process.env.WS_ALLOWED_ORIGINS || ''),
    heartbeatIntervalMs: integerFromEnv('WS_HEARTBEAT_INTERVAL_MS', 30 * 1000),
    heartbeatTimeoutMs: integerFromEnv('WS_HEARTBEAT_TIMEOUT_MS', 60 * 1000)
  },
  tcp: {
    host: process.env.CHAT_TCP_HOST || '127.0.0.1',
    port: integerFromEnv('CHAT_TCP_PORT', 8888),
    maxLineBytes: integerFromEnv('CHAT_TCP_MAX_LINE_BYTES', 256 * 1024),
    internalSecret: process.env.CHATSERVICE_INTERNAL_SECRET || ''
  },
  gateway: {
    maxQueuedMessages: integerFromEnv('GATEWAY_MAX_QUEUED_MESSAGES', 100)
  },
  http: {
    uploadDir: path.resolve(process.env.UPLOAD_DIR || path.join(__dirname, 'uploads')),
    publicUploadBase: process.env.PUBLIC_UPLOAD_BASE_URL || '/uploads',
    maxUploadBytes: integerFromEnv('MAX_UPLOAD_BYTES', 25 * 1024 * 1024),
    backendTimeoutMs: integerFromEnv('BACKEND_HTTP_TIMEOUT_MS', 5000),
    corsOrigin: process.env.CORS_ORIGIN || '*',
    downloadUrlTtlSeconds: integerFromEnv('DOWNLOAD_URL_TTL_SECONDS', 5 * 60)
  }
};
