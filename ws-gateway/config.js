'use strict';

const path = require('node:path');

const { parseAllowedOrigins } = require('./origin-policy');

const MAX_NODE_TIMER_MS = 2147483647;

function positiveIntegerFromEnv(name, fallback, maximum = Number.MAX_SAFE_INTEGER) {
  const value = process.env[name];
  if (value === undefined || value === '') {
    return fallback;
  }

  if (!/^[1-9]\d*$/.test(value)) {
    throw new Error(`${name} must be a positive integer`);
  }
  const parsed = Number(value);
  if (!Number.isSafeInteger(parsed) || parsed > maximum) {
    throw new Error(`${name} must be a positive integer no greater than ${maximum}`);
  }
  return parsed;
}

const config = {
  websocket: {
    host: process.env.WS_HOST || '127.0.0.1',
    port: positiveIntegerFromEnv('WS_PORT', 9000, 65535),
    maxPayloadBytes: positiveIntegerFromEnv('WS_MAX_PAYLOAD_BYTES', 64 * 1024),
    allowedOrigins: parseAllowedOrigins(process.env.WS_ALLOWED_ORIGINS || ''),
    heartbeatIntervalMs: positiveIntegerFromEnv(
      'WS_HEARTBEAT_INTERVAL_MS',
      30 * 1000,
      MAX_NODE_TIMER_MS
    ),
    heartbeatTimeoutMs: positiveIntegerFromEnv(
      'WS_HEARTBEAT_TIMEOUT_MS',
      60 * 1000,
      MAX_NODE_TIMER_MS
    )
  },
  tcp: {
    host: process.env.CHAT_TCP_HOST || '127.0.0.1',
    port: positiveIntegerFromEnv('CHAT_TCP_PORT', 8888, 65535),
    maxLineBytes: positiveIntegerFromEnv(
      'CHAT_TCP_MAX_LINE_BYTES',
      256 * 1024
    ),
    internalSecret: process.env.CHATSERVICE_INTERNAL_SECRET || ''
  },
  gateway: {
    maxQueuedMessages: positiveIntegerFromEnv(
      'GATEWAY_MAX_QUEUED_MESSAGES',
      100
    )
  },
  http: {
    uploadDir: path.resolve(process.env.UPLOAD_DIR || path.join(__dirname, 'uploads')),
    publicUploadBase: process.env.PUBLIC_UPLOAD_BASE_URL || '/uploads',
    maxUploadBytes: positiveIntegerFromEnv(
      'MAX_UPLOAD_BYTES',
      25 * 1024 * 1024
    ),
    backendTimeoutMs: positiveIntegerFromEnv(
      'BACKEND_HTTP_TIMEOUT_MS',
      5000,
      MAX_NODE_TIMER_MS
    ),
    corsOrigin: process.env.CORS_ORIGIN || '*',
    downloadUrlTtlSeconds: positiveIntegerFromEnv(
      'DOWNLOAD_URL_TTL_SECONDS',
      5 * 60,
      60 * 60
    )
  }
};

if (config.websocket.heartbeatTimeoutMs <=
    config.websocket.heartbeatIntervalMs) {
  throw new Error(
    'WS_HEARTBEAT_TIMEOUT_MS must be greater than WS_HEARTBEAT_INTERVAL_MS'
  );
}

module.exports = config;
