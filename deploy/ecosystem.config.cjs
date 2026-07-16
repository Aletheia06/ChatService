// SAFETY INTERLOCK: the current cloud target is UNKNOWN. This historical template
// must not be used to start or restart services until deploy/TARGET_STATUS.md is satisfied.
const { parseAllowedOrigins } = require('../ws-gateway/origin-policy');

const internalSecret = process.env.CHATSERVICE_INTERNAL_SECRET || '';
const allowedOriginsValue = process.env.WS_ALLOWED_ORIGINS || '';
const allowedOrigins = parseAllowedOrigins(allowedOriginsValue);

if (internalSecret.length < 32) {
  throw new Error(
    'CHATSERVICE_INTERNAL_SECRET must be provided with at least 32 characters'
  );
}

if (allowedOrigins.length === 0) {
  throw new Error('WS_ALLOWED_ORIGINS must contain at least one exact origin');
}

module.exports = {
  apps: [
    {
      name: 'chat-ws-gateway',
      cwd: '/opt/aletheia-chat/ws-gateway',
      script: 'server.js',
      env: {
        NODE_ENV: 'production',
        WS_HOST: '127.0.0.1',
        WS_PORT: '9000',
        CHAT_TCP_HOST: '127.0.0.1',
        CHAT_TCP_PORT: '8888',
        CHATSERVICE_INTERNAL_SECRET: internalSecret,
        WS_ALLOWED_ORIGINS: allowedOriginsValue,
        UPLOAD_DIR: '/var/lib/aletheia-chat/uploads',
        PUBLIC_UPLOAD_BASE_URL: '/uploads',
        MAX_UPLOAD_BYTES: String(25 * 1024 * 1024),
        CORS_ORIGIN: process.env.CORS_ORIGIN || allowedOrigins[0]
      },
      autorestart: true,
      max_restarts: 10,
      restart_delay: 3000,
      time: true
    }
  ]
};
