'use strict';

const assert = require('node:assert/strict');
const path = require('node:path');
const { spawnSync } = require('node:child_process');
const test = require('node:test');

const repositoryRoot = path.resolve(__dirname, '..');

function loadDeploymentConfig(secret, allowedOrigins) {
  return spawnSync(
    process.execPath,
    ['-e', [
      "const config = require('./deploy/ecosystem.config.cjs');",
      "const value = config.apps[0].env.CHATSERVICE_INTERNAL_SECRET;",
      "const origins = config.apps[0].env.WS_ALLOWED_ORIGINS;",
      "if (value !== process.env.CHATSERVICE_INTERNAL_SECRET) process.exit(3);",
      "if (origins !== process.env.WS_ALLOWED_ORIGINS) process.exit(4);"
    ].join('')],
    {
      cwd: repositoryRoot,
      encoding: 'utf8',
      env: {
        ...process.env,
        CHATSERVICE_INTERNAL_SECRET: secret,
        WS_ALLOWED_ORIGINS: allowedOrigins,
        CHATSERVICE_INSTALL_DIR: '/srv/chatservice-test',
        CHATSERVICE_STATE_DIR: '/srv/chatservice-state-test',
        TLS_CERT_FILE: '/run/secrets/chatservice-test.crt',
        TLS_KEY_FILE: '/run/secrets/chatservice-test.key',
        TLS_LISTEN_HOST: '127.0.0.1',
        TLS_LISTEN_PORT: '9443'
      }
    }
  );
}

test('production gateway config fails closed without the shared secret', () => {
  const missing = loadDeploymentConfig('', 'https://chat.example.test');
  assert.notEqual(missing.status, 0);
  assert.match(missing.stderr, /at least 32 characters/);

  const configured = loadDeploymentConfig(
    'deployment-config-test-secret-0123456789',
    'https://chat.example.test'
  );
  assert.equal(configured.status, 0, configured.stderr);
});

test('production gateway config requires exact origins from the environment', () => {
  const secret = 'deployment-config-test-secret-0123456789';

  const missing = loadDeploymentConfig(secret, '');
  assert.notEqual(missing.status, 0);
  assert.match(missing.stderr, /at least one exact origin/);

  const wildcard = loadDeploymentConfig(secret, '*');
  assert.notEqual(wildcard.status, 0);
  assert.match(wildcard.stderr, /wildcard origins/);

  const configured = loadDeploymentConfig(
    secret,
    'https://chat.example.test,http://127.0.0.1:8080'
  );
  assert.equal(configured.status, 0, configured.stderr);
});
