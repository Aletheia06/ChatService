'use strict';

const assert = require('node:assert/strict');
const fs = require('node:fs');
const net = require('node:net');
const os = require('node:os');
const path = require('node:path');
const { spawn, spawnSync } = require('node:child_process');
const test = require('node:test');
const tls = require('node:tls');

const { createTlsProxy } = require('../tools/tls-proxy');

function runOpenSsl(args, cwd) {
  const result = spawnSync('openssl', args, { cwd, encoding: 'utf8' });
  assert.equal(result.status, 0, result.stderr);
}

function createCertificates(directory) {
  fs.writeFileSync(
    path.join(directory, 'openssl.cnf'),
    '[req]\n' +
      'distinguished_name=req_distinguished_name\n' +
      'x509_extensions=v3_ca\n' +
      '[req_distinguished_name]\n' +
      '[v3_ca]\n' +
      'basicConstraints=critical,CA:TRUE\n' +
      'keyUsage=critical,keyCertSign,cRLSign\n' +
      'subjectKeyIdentifier=hash\n' +
      'authorityKeyIdentifier=keyid:always,issuer\n',
    'utf8'
  );
  runOpenSsl([
    'req', '-x509', '-newkey', 'rsa:2048', '-nodes',
    '-keyout', 'ca-key.pem', '-out', 'ca.pem',
    '-subj', '/CN=ChatService Stage 2 Test CA', '-days', '1',
    '-config', 'openssl.cnf'
  ], directory);
  runOpenSsl([
    'req', '-newkey', 'rsa:2048', '-nodes',
    '-keyout', 'server-key.pem', '-out', 'server.csr',
    '-subj', '/CN=localhost', '-config', 'openssl.cnf'
  ], directory);
  fs.writeFileSync(
    path.join(directory, 'server.ext'),
    'subjectAltName=DNS:localhost\nextendedKeyUsage=serverAuth\n',
    'utf8'
  );
  runOpenSsl([
    'x509', '-req', '-in', 'server.csr',
    '-CA', 'ca.pem', '-CAkey', 'ca-key.pem', '-CAcreateserial',
    '-out', 'server.pem', '-days', '1', '-sha256', '-extfile', 'server.ext'
  ], directory);

  const ca = fs.readFileSync(path.join(directory, 'ca.pem'));
  const leaf = fs.readFileSync(path.join(directory, 'server.pem'));
  return {
    ca,
    cert: Buffer.concat([leaf, ca]),
    key: fs.readFileSync(path.join(directory, 'server-key.pem'))
  };
}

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

function connectTls(port, options = {}) {
  return new Promise((resolve, reject) => {
    const socket = tls.connect({
      host: '127.0.0.1',
      port,
      rejectUnauthorized: true,
      ...options
    });
    socket.once('secureConnect', () => resolve(socket));
    socket.once('error', reject);
  });
}

function waitForJsonLine(socket, expectedType) {
  return new Promise((resolve, reject) => {
    let buffer = '';
    const timeout = setTimeout(() => {
      cleanup();
      reject(new Error(`timed out waiting for ${expectedType}`));
    }, 5000);

    function cleanup() {
      clearTimeout(timeout);
      socket.removeListener('data', onData);
      socket.removeListener('error', onError);
    }

    function onError(error) {
      cleanup();
      reject(error);
    }

    function onData(chunk) {
      buffer += chunk.toString('utf8');
      while (true) {
        const newline = buffer.indexOf('\n');
        if (newline < 0) {
          return;
        }
        const line = buffer.slice(0, newline).trim();
        buffer = buffer.slice(newline + 1);
        if (line === '') {
          continue;
        }
        const message = JSON.parse(line);
        if (message.type === expectedType) {
          cleanup();
          resolve(message);
          return;
        }
      }
    }

    socket.on('data', onData);
    socket.once('error', onError);
  });
}

function runQtProbe(executable, host, port, caPath) {
  return new Promise((resolve, reject) => {
    const child = spawn(executable, [host, String(port), caPath], {
      env: process.env,
      windowsHide: true
    });
    let stderr = '';
    let stdout = '';
    child.stdout.setEncoding('utf8');
    child.stdout.on('data', (chunk) => { stdout += chunk; });
    child.stderr.setEncoding('utf8');
    child.stderr.on('data', (chunk) => { stderr += chunk; });
    child.once('error', reject);
    child.once('exit', (code) => resolve({ code, stderr, stdout }));
  });
}

test('TLS proxy forwards JSON-Line login only after certificate validation', async (t) => {
  const directory = fs.mkdtempSync(path.join(os.tmpdir(), 'chatservice-tls-'));
  t.after(() => fs.rmSync(directory, { recursive: true, force: true }));
  const certificates = createCertificates(directory);

  const backend = net.createServer((socket) => {
    let buffer = '';
    socket.setEncoding('utf8');
    socket.on('data', (chunk) => {
      buffer += chunk;
      const newline = buffer.indexOf('\n');
      if (newline < 0) {
        return;
      }
      const request = JSON.parse(buffer.slice(0, newline));
      assert.equal(request.type, 'login');
      socket.end(`${JSON.stringify({
        type: 'login_result',
        success: 'true',
        username: request.username
      })}\n`);
    });
  });
  const backendAddress = await listen(backend);
  t.after(() => close(backend));

  const proxy = createTlsProxy({
    listenHost: '127.0.0.1',
    listenPort: 0,
    backendHost: '127.0.0.1',
    backendPort: backendAddress.port,
    cert: certificates.cert,
    key: certificates.key
  });
  const proxyAddress = await proxy.start();
  t.after(() => proxy.close());

  const socket = await connectTls(proxyAddress.port, {
    ca: certificates.ca,
    servername: 'localhost'
  });
  const response = new Promise((resolve) => socket.once('data', resolve));
  socket.write(`${JSON.stringify({
    type: 'login',
    username: 'stage2_alice',
    password: 'test-only-password'
  })}\n`);
  assert.match((await response).toString('utf8'), /"type":"login_result"/);
  socket.destroy();
});

test('TLS proxy rejects wrong CA, wrong hostname, and plaintext downgrade', async (t) => {
  const directory = fs.mkdtempSync(path.join(os.tmpdir(), 'chatservice-tls-fail-'));
  t.after(() => fs.rmSync(directory, { recursive: true, force: true }));
  const certificates = createCertificates(directory);

  const backend = net.createServer((socket) => socket.pipe(socket));
  const backendAddress = await listen(backend);
  t.after(() => close(backend));

  const proxy = createTlsProxy({
    listenHost: '127.0.0.1',
    listenPort: 0,
    backendHost: '127.0.0.1',
    backendPort: backendAddress.port,
    cert: certificates.cert,
    key: certificates.key
  });
  const proxyAddress = await proxy.start();
  t.after(() => proxy.close());

  await assert.rejects(
    connectTls(proxyAddress.port, { servername: 'localhost' }),
    /certificate|self-signed|issuer/i
  );
  await assert.rejects(
    connectTls(proxyAddress.port, {
      ca: certificates.ca,
      servername: 'wrong.example.test'
    }),
    /hostname|altnames/i
  );

  const resetSocket = await connectTls(proxyAddress.port, {
    ca: certificates.ca,
    servername: 'localhost'
  });
  resetSocket.once('error', () => {});
  resetSocket.destroy(new Error('simulated client reset'));
  await new Promise((resolve) => setTimeout(resolve, 25));
  const connectionAfterReset = await connectTls(proxyAddress.port, {
    ca: certificates.ca,
    servername: 'localhost'
  });
  connectionAfterReset.destroy();

  const plaintextResult = await new Promise((resolve) => {
    const socket = net.createConnection({ host: '127.0.0.1', port: proxyAddress.port });
    let received = '';
    socket.setEncoding('utf8');
    socket.on('connect', () => socket.write('{"type":"login"}\n'));
    socket.on('data', (chunk) => { received += chunk; });
    socket.on('close', () => resolve(received));
    socket.on('error', () => resolve(received));
  });
  assert.doesNotMatch(plaintextResult, /login_result/);
});

test('TLS proxy refuses a non-loopback plaintext backend', () => {
  assert.throws(() => createTlsProxy({
    listenHost: '127.0.0.1',
    listenPort: 9443,
    backendHost: '192.0.2.10',
    backendPort: 8888,
    cert: Buffer.from('unused'),
    key: Buffer.from('unused')
  }), /loopback/i);
});

test('TLS proxy rejects partially numeric port configuration', () => {
  assert.throws(() => createTlsProxy({
    listenHost: '127.0.0.1',
    listenPort: '9443junk',
    backendHost: '127.0.0.1',
    backendPort: 8888,
    cert: Buffer.from('unused'),
    key: Buffer.from('unused')
  }), /valid TCP port/);
});

test('TLS client logs in through the real ChatService server', {
  skip: process.env.CHAT_TEST_REAL_SERVER === '1'
    ? false
    : 'CHAT_TEST_REAL_SERVER=1 is required'
}, async (t) => {
  const directory = fs.mkdtempSync(path.join(os.tmpdir(), 'chatservice-real-tls-'));
  t.after(() => fs.rmSync(directory, { recursive: true, force: true }));
  const certificates = createCertificates(directory);
  const backendPort = Number(process.env.CHAT_TEST_TCP_PORT || '8888');

  const proxy = createTlsProxy({
    listenHost: '127.0.0.1',
    listenPort: 0,
    backendHost: '127.0.0.1',
    backendPort,
    cert: certificates.cert,
    key: certificates.key
  });
  const proxyAddress = await proxy.start();
  t.after(() => proxy.close());

  const socket = await connectTls(proxyAddress.port, {
    ca: certificates.ca,
    servername: 'localhost'
  });
  t.after(() => socket.destroy());

  const username = `stage2_real_${process.pid}_${Date.now()}`;
  const password = 'stage2-real-password';
  socket.write(`${JSON.stringify({
    type: 'register',
    username,
    display_name: 'Stage 2 Real Login',
    password
  })}\n`);
  const registration = await waitForJsonLine(socket, 'register_result');
  assert.equal(registration.success, 'true');

  socket.write(`${JSON.stringify({
    type: 'login',
    username,
    password: 'wrong-password'
  })}\n`);
  const rejected = await waitForJsonLine(socket, 'login_result');
  assert.equal(rejected.success, 'false');

  socket.write(`${JSON.stringify({ type: 'login', username, password })}\n`);
  const login = await waitForJsonLine(socket, 'login_result');
  assert.equal(login.success, 'true');
  assert.match(login.token, /^[0-9a-f]{64}$/);
  assert.equal(login.duplicate_policy, 'allow_multiple_devices');
  assert.ok(Number(login.expires_at) > Math.floor(Date.now() / 1000));
});

test('Qt client validates the TLS chain and hostname before login', {
  skip: process.env.CHAT_QT_TLS_PROBE ? false : 'CHAT_QT_TLS_PROBE is required'
}, async (t) => {
  const directory = fs.mkdtempSync(path.join(os.tmpdir(), 'chatservice-qt-tls-'));
  t.after(() => fs.rmSync(directory, { recursive: true, force: true }));
  const certificates = createCertificates(directory);

  const wrongDirectory = path.join(directory, 'wrong-ca');
  fs.mkdirSync(wrongDirectory);
  const wrongCertificates = createCertificates(wrongDirectory);

  const backend = net.createServer((socket) => {
    socket.setEncoding('utf8');
    socket.once('data', (line) => {
      let request;
      try {
        request = JSON.parse(line.trim());
      } catch {
        socket.destroy();
        return;
      }
      socket.end(`${JSON.stringify({
        type: 'login_result',
        success: 'true',
        username: request.username
      })}\n`);
    });
  });
  const backendAddress = await listen(backend);
  t.after(() => close(backend));

  const proxy = createTlsProxy({
    listenHost: '::',
    listenPort: 0,
    backendHost: '127.0.0.1',
    backendPort: backendAddress.port,
    cert: certificates.cert,
    key: certificates.key
  });
  const proxyAddress = await proxy.start();
  t.after(() => proxy.close());

  const executable = process.env.CHAT_QT_TLS_PROBE;
  const trusted = await runQtProbe(
    executable,
    'localhost',
    proxyAddress.port,
    path.join(directory, 'ca.pem')
  );
  assert.equal(trusted.code, 0, `${trusted.stderr}${trusted.stdout}`);

  const wrongCa = await runQtProbe(
    executable,
    'localhost',
    proxyAddress.port,
    path.join(wrongDirectory, 'ca.pem')
  );
  assert.notEqual(wrongCa.code, 0);
  assert.match(wrongCa.stderr, /TLS certificate validation failed/i);

  const wrongHostname = await runQtProbe(
    executable,
    '127.0.0.1',
    proxyAddress.port,
    path.join(directory, 'ca.pem')
  );
  assert.notEqual(wrongHostname.code, 0);
  assert.match(wrongHostname.stderr, /host name|hostname|certificate validation/i);

  const plaintext = await runQtProbe(
    executable,
    '127.0.0.1',
    backendAddress.port,
    path.join(directory, 'ca.pem')
  );
  assert.notEqual(plaintext.code, 0);
});
