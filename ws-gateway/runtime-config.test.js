'use strict';

const assert = require('node:assert/strict');
const path = require('node:path');
const { spawnSync } = require('node:child_process');
const test = require('node:test');

const configKeys = [
  'WS_HOST',
  'WS_PORT',
  'WS_MAX_PAYLOAD_BYTES',
  'WS_ALLOWED_ORIGINS',
  'WS_HEARTBEAT_INTERVAL_MS',
  'WS_HEARTBEAT_TIMEOUT_MS',
  'CHAT_TCP_HOST',
  'CHAT_TCP_PORT',
  'CHAT_TCP_MAX_LINE_BYTES',
  'CHATSERVICE_INTERNAL_SECRET',
  'GATEWAY_MAX_QUEUED_MESSAGES',
  'UPLOAD_DIR',
  'PUBLIC_UPLOAD_BASE_URL',
  'MAX_UPLOAD_BYTES',
  'BACKEND_HTTP_TIMEOUT_MS',
  'CORS_ORIGIN',
  'DOWNLOAD_URL_TTL_SECONDS'
];

function loadConfig(overrides = {}) {
  const environment = { ...process.env };
  for (const key of configKeys) delete environment[key];
  Object.assign(environment, overrides);
  return spawnSync(
    process.execPath,
    ['-e', "process.stdout.write(JSON.stringify(require('./config')))"],
    {
      cwd: __dirname,
      encoding: 'utf8',
      env: environment
    }
  );
}

test('unset runtime values use documented local defaults', () => {
  const result = loadConfig();
  assert.equal(result.status, 0, result.stderr);
  const config = JSON.parse(result.stdout);
  assert.equal(config.websocket.host, '127.0.0.1');
  assert.equal(config.websocket.port, 9000);
  assert.equal(config.tcp.host, '127.0.0.1');
  assert.equal(config.tcp.port, 8888);
  assert.deepEqual(config.websocket.allowedOrigins, []);
  assert.equal(config.tcp.internalSecret, '');
  assert.equal(path.isAbsolute(config.http.uploadDir), true);
});

test('explicit invalid positive integers fail instead of silently defaulting', () => {
  for (const [name, value] of [
    ['WS_PORT', '0'],
    ['WS_PORT', '12junk'],
    ['WS_PORT', '65536'],
    ['CHAT_TCP_PORT', '-1'],
    ['WS_MAX_PAYLOAD_BYTES', 'not-a-number'],
    ['GATEWAY_MAX_QUEUED_MESSAGES', '1.5'],
    ['DOWNLOAD_URL_TTL_SECONDS', '3601']
  ]) {
    const result = loadConfig({ [name]: value });
    assert.notEqual(result.status, 0, `${name}=${value} should fail`);
    assert.match(result.stderr, new RegExp(name));
  }
});

test('heartbeat timeout must be greater than its check interval', () => {
  const invalid = loadConfig({
    WS_HEARTBEAT_INTERVAL_MS: '60000',
    WS_HEARTBEAT_TIMEOUT_MS: '30000'
  });
  assert.notEqual(invalid.status, 0);
  assert.match(invalid.stderr, /WS_HEARTBEAT_TIMEOUT_MS/);

  const valid = loadConfig({
    WS_PORT: '9100',
    CHAT_TCP_PORT: '8899',
    WS_HEARTBEAT_INTERVAL_MS: '15000',
    WS_HEARTBEAT_TIMEOUT_MS: '45000',
    WS_ALLOWED_ORIGINS: 'https://chat.example.invalid'
  });
  assert.equal(valid.status, 0, valid.stderr);
  const config = JSON.parse(valid.stdout);
  assert.equal(config.websocket.port, 9100);
  assert.equal(config.tcp.port, 8899);
  assert.deepEqual(config.websocket.allowedOrigins,
                   ['https://chat.example.invalid']);
});

test('Node timer configuration rejects values above the runtime limit', () => {
  for (const overrides of [
    { WS_HEARTBEAT_INTERVAL_MS: '2147483648' },
    {
      WS_HEARTBEAT_INTERVAL_MS: '1000',
      WS_HEARTBEAT_TIMEOUT_MS: '2147483648'
    },
    { BACKEND_HTTP_TIMEOUT_MS: '2147483648' }
  ]) {
    const [name] = Object.keys(overrides).filter(
      (key) => overrides[key] === '2147483648'
    );
    const result = loadConfig(overrides);
    assert.notEqual(result.status, 0, `${name} should reject timer overflow`);
    assert.match(result.stderr, new RegExp(name));
  }
});
