'use strict';

const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');
const { spawnSync } = require('node:child_process');
const test = require('node:test');

const root = path.resolve(__dirname, '..');
const deployDir = path.join(root, 'deploy');

function read(relativePath) {
  return fs.readFileSync(path.join(root, relativePath), 'utf8');
}

test('deployment remains blocked until a new target is confirmed', () => {
  const targetStatus = read('deploy/TARGET_STATUS.md');
  assert.match(targetStatus, /BLOCKED.*TARGET UNKNOWN/);
  assert.match(targetStatus, /explicitly confirms/i);
  assert.match(targetStatus, /read-only preflight/i);
  assert.match(targetStatus, /backup/i);
});

test('active deployment templates contain no historical target identity', () => {
  const forbidden = [
    /aletheia6\.top/i,
    /\/opt\/aletheia-chat/i,
    /\/var\/lib\/aletheia-chat/i,
    /\/var\/www\/aletheia-chat/i
  ];
  for (const entry of fs.readdirSync(deployDir)) {
    const fullPath = path.join(deployDir, entry);
    if (!fs.statSync(fullPath).isFile()) continue;
    const content = fs.readFileSync(fullPath, 'utf8');
    for (const pattern of forbidden) {
      assert.doesNotMatch(content, pattern, `${entry} contains ${pattern}`);
    }
  }
});

test('nginx template exposes only the reviewed web gateway routes', () => {
  const nginx = read('deploy/chatservice.nginx.template');
  assert.match(nginx, /@CHAT_HOSTNAMES@/);
  assert.match(nginx, /location \/ws/);
  assert.match(nginx, /location = \/api\/upload/);
  assert.match(nginx, /location \^~ \/api\/files\//);
  assert.match(nginx, /location \^~ \/uploads\//);
  assert.match(nginx, /@TLS_CERTIFICATE@/);
  assert.doesNotMatch(nginx, /proxy_pass\s+https?:\/\/(?!127\.0\.0\.1)/);
});

test('PM2 template defaults to the web gateway and makes native TLS explicit', () => {
  const script = path.join(deployDir, 'ecosystem.config.cjs');
  const missing = spawnSync(process.execPath, ['-e', `require(${JSON.stringify(script)})`], {
    encoding: 'utf8',
    env: {}
  });
  assert.notEqual(missing.status, 0);

  const environment = {
    PATH: process.env.PATH || '',
    CHATSERVICE_INSTALL_DIR: '/srv/chatservice',
    CHATSERVICE_STATE_DIR: '/srv/chatservice-state',
    CHATSERVICE_INTERNAL_SECRET: 'x'.repeat(32),
    WS_ALLOWED_ORIGINS: 'https://chat.example.test',
  };
  const loaded = spawnSync(process.execPath, ['-e', [
    `const config = require(${JSON.stringify(script)});`,
    'process.stdout.write(JSON.stringify(config));'
  ].join('')], { encoding: 'utf8', env: environment });
  assert.equal(loaded.status, 0, loaded.stderr);
  const config = JSON.parse(loaded.stdout);
  assert.deepEqual(config.apps.map((app) => app.name), ['chatservice-ws-gateway']);
  assert.equal(config.apps[0].env.CHAT_TCP_HOST, '127.0.0.1');

  const nativeTlsEnvironment = {
    ...environment,
    ENABLE_NATIVE_TLS: 'true',
    TLS_CERT_FILE: '/run/secrets/chat.crt',
    TLS_KEY_FILE: '/run/secrets/chat.key',
    TLS_LISTEN_HOST: '0.0.0.0',
    TLS_LISTEN_PORT: '9443'
  };
  const nativeTls = spawnSync(process.execPath, ['-e', [
    `const config = require(${JSON.stringify(script)});`,
    'process.stdout.write(JSON.stringify(config));'
  ].join('')], { encoding: 'utf8', env: nativeTlsEnvironment });
  assert.equal(nativeTls.status, 0, nativeTls.stderr);
  const nativeTlsConfig = JSON.parse(nativeTls.stdout);
  assert.deepEqual(nativeTlsConfig.apps.map((app) => app.name), [
    'chatservice-ws-gateway',
    'chatservice-tls-entry'
  ]);
  assert.equal(nativeTlsConfig.apps[1].env.CHAT_TCP_HOST, '127.0.0.1');

  const incompleteNativeTls = spawnSync(process.execPath, ['-e',
    `require(${JSON.stringify(script)})`
  ], {
    encoding: 'utf8',
    env: { ...environment, ENABLE_NATIVE_TLS: 'true' }
  });
  assert.notEqual(incompleteNativeTls.status, 0);
  assert.match(incompleteNativeTls.stderr, /TLS_CERT_FILE is required/);
});
