'use strict';

const assert = require('node:assert/strict');
const fs = require('node:fs');
const net = require('node:net');
const os = require('node:os');
const path = require('node:path');
const test = require('node:test');
const { WebSocket } = require('ws');

const { createGateway } = require('./server');
const { parseAllowedOrigins } = require('./origin-policy');

function listen(server) {
  return new Promise((resolve, reject) => {
    server.once('error', reject);
    server.listen(0, '127.0.0.1', () => {
      server.removeListener('error', reject);
      resolve(server.address());
    });
  });
}

function close(server) {
  return new Promise((resolve) => server.close(resolve));
}

function connectWebSocket(url, origin) {
  return new Promise((resolve, reject) => {
    const options = origin === undefined ? {} : { origin };
    const socket = new WebSocket(url, options);

    socket.once('open', () => {
      socket.close();
      resolve({ accepted: true, statusCode: 101 });
    });
    socket.once('unexpected-response', (_request, response) => {
      response.resume();
      resolve({ accepted: false, statusCode: response.statusCode });
    });
    socket.once('error', reject);
  });
}

test('WebSocket upgrade accepts only explicitly configured exact origins', async (t) => {
  const backend = net.createServer((socket) => socket.on('data', () => {}));
  const backendAddress = await listen(backend);
  t.after(() => close(backend));

  const uploadDir = fs.mkdtempSync(path.join(os.tmpdir(), 'chatservice-origin-'));
  t.after(() => fs.rmSync(uploadDir, { recursive: true, force: true }));

  const allowedOrigins = parseAllowedOrigins(
    'https://chat.example.test,http://127.0.0.1:8080'
  );
  const gateway = createGateway({
    websocket: {
      host: '127.0.0.1',
      port: 0,
      maxPayloadBytes: 64 * 1024,
      allowedOrigins
    },
    tcp: {
      host: '127.0.0.1',
      port: backendAddress.port,
      maxLineBytes: 256 * 1024,
      internalSecret: ''
    },
    gateway: { maxQueuedMessages: 10 },
    http: {
      uploadDir,
      publicUploadBase: '/uploads',
      maxUploadBytes: 1024,
      backendTimeoutMs: 1000,
      corsOrigin: 'https://chat.example.test'
    }
  });
  const gatewayAddress = await gateway.start();
  t.after(() => gateway.close());

  const url = `ws://127.0.0.1:${gatewayAddress.port}/ws`;

  assert.deepEqual(
    await connectWebSocket(url, 'https://chat.example.test'),
    { accepted: true, statusCode: 101 }
  );
  assert.deepEqual(
    await connectWebSocket(url, 'http://127.0.0.1:8080'),
    { accepted: true, statusCode: 101 }
  );

  for (const origin of [
    'https://evil.example.test',
    'https://chat.example.test.evil.invalid',
    'https://prefix-chat.example.test'
  ]) {
    assert.deepEqual(
      await connectWebSocket(url, origin),
      { accepted: false, statusCode: 403 }
    );
  }

  assert.deepEqual(
    await connectWebSocket(url, undefined),
    { accepted: false, statusCode: 403 }
  );
});

test('Origin configuration rejects wildcard and non-origin values', () => {
  assert.throws(() => parseAllowedOrigins('*'), /wildcard/i);
  assert.throws(
    () => parseAllowedOrigins('https://chat.example.test/path'),
    /origin/i
  );
  assert.deepEqual(parseAllowedOrigins(''), []);
});
