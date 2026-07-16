'use strict';

const assert = require('node:assert/strict');
const path = require('node:path');
const { spawnSync } = require('node:child_process');
const test = require('node:test');

const repositoryRoot = path.resolve(__dirname, '..');

function loadDeploymentConfig(secret) {
  return spawnSync(
    process.execPath,
    ['-e', [
      "const config = require('./deploy/ecosystem.config.cjs');",
      "const value = config.apps[0].env.CHATSERVICE_INTERNAL_SECRET;",
      "if (value !== process.env.CHATSERVICE_INTERNAL_SECRET) process.exit(3);"
    ].join('')],
    {
      cwd: repositoryRoot,
      encoding: 'utf8',
      env: {
        ...process.env,
        CHATSERVICE_INTERNAL_SECRET: secret
      }
    }
  );
}

test('production gateway config fails closed without the shared secret', () => {
  const missing = loadDeploymentConfig('');
  assert.notEqual(missing.status, 0);
  assert.match(missing.stderr, /at least 32 characters/);

  const configured = loadDeploymentConfig('deployment-config-test-secret-0123456789');
  assert.equal(configured.status, 0, configured.stderr);
});
