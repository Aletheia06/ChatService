'use strict';

const fs = require('node:fs');
const net = require('node:net');
const tls = require('node:tls');

function positivePort(value, name, allowZero = false) {
  const text = String(value);
  if (!/^\d+$/.test(text)) {
    throw new Error(`${name} must be a valid TCP port`);
  }
  const port = Number(text);
  const minimum = allowZero ? 0 : 1;
  if (!Number.isInteger(port) || port < minimum || port > 65535) {
    throw new Error(`${name} must be a valid TCP port`);
  }
  return port;
}

function requireLoopback(host) {
  if (host !== '127.0.0.1' && host !== '::1') {
    throw new Error('TLS proxy plaintext backend must use a loopback address');
  }
}

function createTlsProxy(options) {
  const listenHost = options.listenHost || '127.0.0.1';
  const listenPort = positivePort(options.listenPort, 'listenPort', true);
  const backendHost = options.backendHost || '127.0.0.1';
  const backendPort = positivePort(options.backendPort, 'backendPort');
  requireLoopback(backendHost);

  const sockets = new Set();
  const server = tls.createServer({
    cert: options.cert,
    key: options.key,
    minVersion: 'TLSv1.2',
    requestCert: false
  }, (client) => {
    const backend = net.createConnection({ host: backendHost, port: backendPort });
    const pair = { backend, client };
    sockets.add(pair);

    client.setNoDelay(true);
    backend.setNoDelay(true);
    client.pipe(backend);
    backend.pipe(client);

    function release() {
      sockets.delete(pair);
    }

    client.once('close', () => {
      if (!backend.destroyed) {
        backend.destroy();
      }
      release();
    });
    client.once('error', () => {
      if (!backend.destroyed) {
        backend.destroy();
      }
      release();
    });
    backend.once('close', () => {
      if (!client.destroyed) {
        client.destroy();
      }
      release();
    });
    backend.once('error', () => {
      if (!client.destroyed) {
        client.destroy();
      }
    });
  });

  server.on('tlsClientError', (error, socket) => {
    console.warn(JSON.stringify({
      event: 'tls_client_rejected',
      peer: socket.remoteAddress || 'unknown',
      code: error.code || 'TLS_ERROR'
    }));
  });

  function start() {
    return new Promise((resolve, reject) => {
      const onStartupError = (error) => reject(error);
      server.once('error', onStartupError);
      server.listen(listenPort, listenHost, () => {
        server.removeListener('error', onStartupError);
        resolve(server.address());
      });
    });
  }

  function close() {
    for (const pair of sockets) {
      pair.client.destroy();
      pair.backend.destroy();
    }
    sockets.clear();
    return new Promise((resolve) => server.close(resolve));
  }

  return { close, server, start };
}

function loadOptionsFromEnvironment(environment = process.env) {
  const certPath = environment.TLS_CERT_FILE || '';
  const keyPath = environment.TLS_KEY_FILE || '';
  if (certPath === '' || keyPath === '') {
    throw new Error('TLS_CERT_FILE and TLS_KEY_FILE are required');
  }

  return {
    listenHost: environment.TLS_LISTEN_HOST || '127.0.0.1',
    listenPort: environment.TLS_LISTEN_PORT || '9443',
    backendHost: environment.CHAT_TCP_HOST || '127.0.0.1',
    backendPort: environment.CHAT_TCP_PORT || '8888',
    cert: fs.readFileSync(certPath),
    key: fs.readFileSync(keyPath)
  };
}

if (require.main === module) {
  let proxy;
  try {
    proxy = createTlsProxy(loadOptionsFromEnvironment());
  } catch (error) {
    console.error(`TLS proxy configuration error: ${error.message}`);
    process.exit(1);
  }

  proxy.start().then((address) => {
    console.log(
      `TLS proxy listening on ${address.address}:${address.port}; plaintext backend is loopback-only`
    );
  }).catch((error) => {
    console.error(`TLS proxy startup error: ${error.message}`);
    process.exit(1);
  });

  process.on('SIGINT', () => {
    proxy.close().then(() => process.exit(0));
  });
}

module.exports = {
  createTlsProxy,
  loadOptionsFromEnvironment
};
