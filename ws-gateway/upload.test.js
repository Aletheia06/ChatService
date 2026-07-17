'use strict';

const assert = require('node:assert/strict');
const fs = require('node:fs');
const http = require('node:http');
const net = require('node:net');
const os = require('node:os');
const path = require('node:path');
const test = require('node:test');

const { ensureUploadDirectory, handleHttpRequest } = require('./upload');

function listen(server) {
  return new Promise((resolve, reject) => {
    server.once('error', reject);
    server.listen(0, '127.0.0.1', () => {
      server.removeListener('error', reject);
      resolve(server.address().port);
    });
  });
}

function close(server) {
  return new Promise((resolve) => server.close(resolve));
}

async function abortMultipartUpload(port, token) {
  const boundary = 'chatservice-aborted-upload';
  const prefix = [
    `--${boundary}`,
    'Content-Disposition: form-data; name="file"; filename="partial.png"',
    'Content-Type: image/png',
    '',
    ''
  ].join('\r\n');
  const socket = net.createConnection({ host: '127.0.0.1', port });
  await new Promise((resolve, reject) => {
    socket.once('connect', resolve);
    socket.once('error', reject);
  });
  socket.write([
    'POST /api/upload HTTP/1.1',
    'Host: 127.0.0.1',
    `Authorization: Bearer ${token}`,
    `Content-Type: multipart/form-data; boundary=${boundary}`,
    'Content-Length: 100000',
    'Connection: close',
    '',
    `${prefix}${'x'.repeat(4096)}`
  ].join('\r\n'));
  await new Promise((resolve) => setTimeout(resolve, 250));
  socket.destroy();
}

async function waitForNoTemporaryUploads(directory, timeoutMs = 2000) {
  const deadline = Date.now() + timeoutMs;
  while (Date.now() < deadline) {
    const names = await fs.promises.readdir(directory);
    if (!names.some((name) => name.endsWith('.uploading'))) {
      return names;
    }
    await new Promise((resolve) => setTimeout(resolve, 25));
  }
  return fs.promises.readdir(directory);
}

test('authenticated uploads enforce access, limits, and cleanup', async () => {
  const uploadDir = await fs.promises.mkdtemp(path.join(os.tmpdir(), 'chatservice-upload-'));
  const token = 'a'.repeat(64);
  const internalSecret = 'phase-01-internal-secret-for-tests';
  const registeredFiles = new Map();
  const accessibleFiles = new Set();

  const backend = net.createServer((socket) => {
    socket.setEncoding('utf8');
    socket.write('{"type":"ok","message":"connected"}\n');
    let buffer = '';
    socket.on('data', (chunk) => {
      buffer += chunk;
      const newline = buffer.indexOf('\n');
      if (newline < 0) {
        return;
      }
      const request = JSON.parse(buffer.slice(0, newline));
      if (request.type === 'validate_session' && request.token === token) {
        socket.write('{"type":"session_valid","username":"alice","user_id":"1"}\n');
      } else if (request.type === 'register_file' &&
                 request.internal_secret === internalSecret) {
        registeredFiles.set(request.file_id, request);
        socket.write(`${JSON.stringify({
          ...request,
          type: 'file_metadata',
          success: 'true'
        })}\n`);
      } else if (request.type === 'authorize_file_download' &&
                 request.internal_secret === internalSecret &&
                 request.token === token &&
                 accessibleFiles.has(request.file_id)) {
        const file = registeredFiles.get(request.file_id);
        socket.write(`${JSON.stringify({
          type: 'file_download_authorized',
          success: 'true',
          file_id: file.file_id,
          stored_filename: file.stored_filename,
          original_filename: file.original_filename,
          mime_type: file.mime_type,
          size: file.size
        })}\n`);
      } else {
        socket.write('{"type":"error","message":"rejected"}\n');
      }
    });
  });
  const backendPort = await listen(backend);

  const config = {
    tcp: {
      host: '127.0.0.1',
      port: backendPort,
      internalSecret
    },
    http: {
      uploadDir,
      publicUploadBase: '/uploads',
      maxUploadBytes: 16,
      backendTimeoutMs: 2000,
      corsOrigin: '*',
      downloadUrlTtlSeconds: 60
    }
  };
  await ensureUploadDirectory(config);
  const gateway = http.createServer((request, response) => {
    handleHttpRequest(request, response, config);
  });
  const gatewayPort = await listen(gateway);

  try {
    const form = new FormData();
    form.append('file', new Blob([Buffer.from([1, 2, 3, 4])], {
      type: 'image/png'
    }), 'photo.png');
    const uploadResponse = await fetch(`http://127.0.0.1:${gatewayPort}/api/upload`, {
      method: 'POST',
      headers: {
        Authorization: `Bearer ${token}`
      },
      body: form
    });
    const metadata = await uploadResponse.json();
    assert.equal(uploadResponse.status, 201, JSON.stringify(metadata));
    assert.equal(metadata.mime_type, 'image/png');
    assert.match(metadata.file_id, /^[0-9a-f-]{36}$/);

    const unsignedDownload = await fetch(
      `http://127.0.0.1:${gatewayPort}${metadata.url}`
    );
    assert.equal(unsignedDownload.status, 403);

    const prematureGrant = await fetch(
      `http://127.0.0.1:${gatewayPort}/api/files/${metadata.file_id}/download-url`,
      {
        method: 'POST',
        headers: { Authorization: `Bearer ${token}` }
      }
    );
    assert.equal(prematureGrant.status, 403);

    accessibleFiles.add(metadata.file_id);
    const grantResponse = await fetch(
      `http://127.0.0.1:${gatewayPort}/api/files/${metadata.file_id}/download-url`,
      {
        method: 'POST',
        headers: { Authorization: `Bearer ${token}` }
      }
    );
    const grant = await grantResponse.json();
    assert.equal(grantResponse.status, 200, JSON.stringify(grant));
    assert.equal(grant.file_id, metadata.file_id);
    assert.equal(grant.url.includes(token), false);
    const downloadResponse = await fetch(`http://127.0.0.1:${gatewayPort}${grant.url}`);
    assert.equal(downloadResponse.status, 200);
    assert.equal(downloadResponse.headers.get('cache-control'), 'no-store');
    assert.deepEqual(Buffer.from(await downloadResponse.arrayBuffer()), Buffer.from([1, 2, 3, 4]));

    const tamperedUrl = new URL(grant.url, `http://127.0.0.1:${gatewayPort}`);
    tamperedUrl.searchParams.set('signature', '0'.repeat(64));
    const tamperedDownload = await fetch(tamperedUrl);
    assert.equal(tamperedDownload.status, 403);

    const deniedGrant = await fetch(
      `http://127.0.0.1:${gatewayPort}/api/files/${metadata.file_id}/download-url`,
      {
        method: 'POST',
        headers: { Authorization: `Bearer ${'b'.repeat(64)}` }
      }
    );
    assert.equal(deniedGrant.status, 403);

    const textForm = new FormData();
    textForm.append('file', new Blob(['hello file'], {
      type: 'text/plain'
    }), 'notes.txt');
    const textUploadResponse = await fetch(`http://127.0.0.1:${gatewayPort}/api/upload`, {
      method: 'POST',
      headers: {
        Authorization: `Bearer ${token}`
      },
      body: textForm
    });
    assert.equal(textUploadResponse.status, 201);
    const textMetadata = await textUploadResponse.json();
    accessibleFiles.add(textMetadata.file_id);
    const textGrantResponse = await fetch(
      `http://127.0.0.1:${gatewayPort}/api/files/${textMetadata.file_id}/download-url`,
      {
        method: 'POST',
        headers: { Authorization: `Bearer ${token}` }
      }
    );
    const textGrant = await textGrantResponse.json();
    assert.equal(textGrantResponse.status, 200, JSON.stringify(textGrant));
    const textDownload = await fetch(
      `http://127.0.0.1:${gatewayPort}${textGrant.url}`
    );
    assert.equal(await textDownload.text(), 'hello file');

    const rejectedForm = new FormData();
    rejectedForm.append('file', new Blob(['blocked'], {
      type: 'application/octet-stream'
    }), '../blocked.bin');
    const rejectedResponse = await fetch(`http://127.0.0.1:${gatewayPort}/api/upload`, {
      method: 'POST',
      headers: {
        Authorization: `Bearer ${token}`
      },
      body: rejectedForm
    });
    assert.equal(rejectedResponse.status, 400);

    const oversizedForm = new FormData();
    oversizedForm.append('file', new Blob([Buffer.alloc(32)], {
      type: 'image/png'
    }), 'oversized.png');
    const oversizedResponse = await fetch(`http://127.0.0.1:${gatewayPort}/api/upload`, {
      method: 'POST',
      headers: {
        Authorization: `Bearer ${token}`
      },
      body: oversizedForm
    });
    assert.equal(oversizedResponse.status, 400);

    const unauthenticatedForm = new FormData();
    unauthenticatedForm.append('file', new Blob(['no token'], {
      type: 'text/plain'
    }), 'unauthenticated.txt');
    const unauthenticatedResponse = await fetch(
      `http://127.0.0.1:${gatewayPort}/api/upload`,
      { method: 'POST', body: unauthenticatedForm }
    );
    assert.equal(unauthenticatedResponse.status, 401);

    const invalidTokenForm = new FormData();
    invalidTokenForm.append('file', new Blob(['wrong token'], {
      type: 'text/plain'
    }), 'invalid-token.txt');
    const invalidTokenResponse = await fetch(`http://127.0.0.1:${gatewayPort}/api/upload`, {
      method: 'POST',
      headers: {
        Authorization: `Bearer ${'b'.repeat(64)}`
      },
      body: invalidTokenForm
    });
    assert.equal(invalidTokenResponse.status, 401);

    await abortMultipartUpload(gatewayPort, token);
    const storedFiles = await waitForNoTemporaryUploads(uploadDir);
    assert.equal(storedFiles.length, 2, JSON.stringify(storedFiles));
    assert.equal(storedFiles.some((name) => name.endsWith('.uploading')), false);
  } finally {
    await close(gateway);
    await close(backend);
    await fs.promises.rm(uploadDir, { recursive: true, force: true });
  }
});

test('upload endpoint fails closed without an internal gateway secret', async () => {
  const config = {
    tcp: {
      host: '127.0.0.1',
      port: 1,
      internalSecret: ''
    },
    http: {
      uploadDir: os.tmpdir(),
      publicUploadBase: '/uploads',
      maxUploadBytes: 16,
      backendTimeoutMs: 100,
      corsOrigin: '*'
    }
  };
  const gateway = http.createServer((request, response) => {
    handleHttpRequest(request, response, config);
  });
  const gatewayPort = await listen(gateway);

  try {
    const response = await fetch(`http://127.0.0.1:${gatewayPort}/api/upload`, {
      method: 'POST'
    });
    assert.equal(response.status, 503);
    assert.deepEqual(await response.json(), {
      error: 'upload service is not configured'
    });
  } finally {
    await close(gateway);
  }
});
