// SAFETY INTERLOCK: do not use this template until deploy/TARGET_STATUS.md
// is satisfied for a newly confirmed target.
const path = require('node:path');
const { parseAllowedOrigins } = require('../ws-gateway/origin-policy');

function required(name) {
  const value = process.env[name] || '';
  if (!value) throw new Error(`${name} is required`);
  return value;
}

function requiredAbsolutePath(name) {
  const value = required(name);
  if (!value.startsWith('/')) {
    throw new Error(`${name} must be an absolute Linux path`);
  }
  return value;
}

const internalSecret = process.env.CHATSERVICE_INTERNAL_SECRET || '';
const allowedOriginsValue = process.env.WS_ALLOWED_ORIGINS || '';
const allowedOrigins = parseAllowedOrigins(allowedOriginsValue);
const enableNativeTlsValue = process.env.ENABLE_NATIVE_TLS || 'false';

if (!['true', 'false'].includes(enableNativeTlsValue)) {
  throw new Error('ENABLE_NATIVE_TLS must be either true or false');
}
const enableNativeTls = enableNativeTlsValue === 'true';

if (internalSecret.length < 32) {
  throw new Error(
    'CHATSERVICE_INTERNAL_SECRET must contain at least 32 characters'
  );
}
if (allowedOrigins.length === 0) {
  throw new Error('WS_ALLOWED_ORIGINS must contain at least one exact origin');
}

const installDir = requiredAbsolutePath('CHATSERVICE_INSTALL_DIR');
const stateDir = requiredAbsolutePath('CHATSERVICE_STATE_DIR');

const apps = [
  {
    name: 'chatservice-ws-gateway',
    cwd: path.posix.join(installDir, 'ws-gateway'),
    script: 'server.js',
    env: {
      NODE_ENV: 'production',
      WS_HOST: '127.0.0.1',
      WS_PORT: process.env.WS_PORT || '9000',
      CHAT_TCP_HOST: '127.0.0.1',
      CHAT_TCP_PORT: process.env.CHAT_TCP_PORT || '8888',
      CHATSERVICE_INTERNAL_SECRET: internalSecret,
      WS_ALLOWED_ORIGINS: allowedOriginsValue,
      UPLOAD_DIR: path.posix.join(stateDir, 'uploads'),
      PUBLIC_UPLOAD_BASE_URL: '/uploads',
      MAX_UPLOAD_BYTES: process.env.MAX_UPLOAD_BYTES || String(25 * 1024 * 1024),
      CORS_ORIGIN: process.env.CORS_ORIGIN || allowedOrigins[0]
    },
    autorestart: true,
    max_restarts: 10,
    restart_delay: 3000,
    time: true
  }
];

if (enableNativeTls) {
  apps.push(
    {
      name: 'chatservice-tls-entry',
      cwd: installDir,
      script: 'tools/tls-proxy.js',
      env: {
        NODE_ENV: 'production',
        TLS_CERT_FILE: requiredAbsolutePath('TLS_CERT_FILE'),
        TLS_KEY_FILE: requiredAbsolutePath('TLS_KEY_FILE'),
        TLS_LISTEN_HOST: required('TLS_LISTEN_HOST'),
        TLS_LISTEN_PORT: required('TLS_LISTEN_PORT'),
        CHAT_TCP_HOST: '127.0.0.1',
        CHAT_TCP_PORT: process.env.CHAT_TCP_PORT || '8888'
      },
      autorestart: true,
      max_restarts: 10,
      restart_delay: 3000,
      time: true
    }
  );
}

module.exports = { apps };
