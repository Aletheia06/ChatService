'use strict';

const assert = require('node:assert/strict');
const crypto = require('node:crypto');
const fs = require('node:fs');
const net = require('node:net');
const os = require('node:os');
const path = require('node:path');
const test = require('node:test');
const { WebSocket } = require('ws');

const { createGateway } = require('./server');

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

function waitFor(predicate, message, timeoutMs = 1000) {
  return new Promise((resolve, reject) => {
    const deadline = Date.now() + timeoutMs;
    const timer = setInterval(() => {
      if (predicate()) {
        clearInterval(timer);
        resolve();
      } else if (Date.now() >= deadline) {
        clearInterval(timer);
        reject(new Error(message));
      }
    }, 10);
  });
}

function openWebSocket(url) {
  return new Promise((resolve, reject) => {
    const socket = new WebSocket(url, { origin: 'http://127.0.0.1:8080' });
    socket.once('open', () => resolve(socket));
    socket.once('error', reject);
  });
}

function waitForClose(socket) {
  return new Promise((resolve) => socket.once('close', resolve));
}

test('gateway heartbeat keeps responsive clients and reclaims dead bridges', async (t) => {
  const backendSockets = new Set();
  const backend = net.createServer((socket) => {
    backendSockets.add(socket);
    socket.once('close', () => backendSockets.delete(socket));
  });
  const backendAddress = await listen(backend);
  t.after(() => {
    for (const socket of backendSockets) {
      socket.destroy();
    }
    return close(backend);
  });

  const uploadDir = fs.mkdtempSync(path.join(os.tmpdir(), 'chatservice-heartbeat-'));
  t.after(() => fs.rmSync(uploadDir, { recursive: true, force: true }));

  const gateway = createGateway({
    websocket: {
      host: '127.0.0.1',
      port: 0,
      maxPayloadBytes: 64 * 1024,
      allowedOrigins: ['http://127.0.0.1:8080'],
      heartbeatIntervalMs: 20,
      heartbeatTimeoutMs: 80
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
      corsOrigin: 'http://127.0.0.1:8080'
    }
  });
  const address = await gateway.start();
  t.after(() => gateway.close());
  const url = `ws://127.0.0.1:${address.port}/ws`;

  const responsive = await openWebSocket(url);
  await waitFor(() => backendSockets.size === 1, 'responsive backend was not opened');
  await new Promise((resolve) => setTimeout(resolve, 160));
  assert.equal(responsive.readyState, WebSocket.OPEN);
  responsive.close();
  await waitFor(() => backendSockets.size === 0, 'responsive backend was not released');

  const abnormal = await openWebSocket(url);
  await waitFor(() => backendSockets.size === 1, 'abnormal backend was not opened');
  abnormal.terminate();
  await waitFor(() => backendSockets.size === 0, 'abnormal browser backend was not released');

  const backendFirst = await openWebSocket(url);
  await waitFor(() => backendSockets.size === 1, 'backend-first bridge was not opened');
  const backendFirstClosed = waitForClose(backendFirst);
  for (const socket of backendSockets) {
    socket.destroy();
  }
  await backendFirstClosed;
  assert.equal(backendFirst.readyState, WebSocket.CLOSED);

  const raw = net.createConnection({ host: '127.0.0.1', port: address.port });
  let rawResponse = Buffer.alloc(0);
  raw.on('data', (chunk) => { rawResponse = Buffer.concat([rawResponse, chunk]); });
  const rawClosed = Promise.race([
    new Promise((resolve) => raw.once('close', resolve)),
    new Promise((_, reject) => setTimeout(
      () => reject(new Error('unresponsive WebSocket was not closed by heartbeat')),
      1000
    ))
  ]);
  await new Promise((resolve, reject) => {
    raw.once('connect', resolve);
    raw.once('error', reject);
  });
  raw.write([
    'GET /ws HTTP/1.1',
    `Host: 127.0.0.1:${address.port}`,
    'Upgrade: websocket',
    'Connection: Upgrade',
    'Origin: http://127.0.0.1:8080',
    `Sec-WebSocket-Key: ${crypto.randomBytes(16).toString('base64')}`,
    'Sec-WebSocket-Version: 13',
    '',
    ''
  ].join('\r\n'));
  await waitFor(
    () => rawResponse.includes(Buffer.from('101 Switching Protocols')),
    'raw WebSocket upgrade failed'
  );
  await waitFor(() => backendSockets.size === 1, 'unresponsive backend was not opened');
  await rawClosed;
  await waitFor(() => backendSockets.size === 0, 'heartbeat timeout did not release backend');
});
