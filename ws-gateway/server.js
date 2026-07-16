'use strict';

const http = require('node:http');
const net = require('node:net');
const { StringDecoder } = require('node:string_decoder');
const { WebSocket, WebSocketServer } = require('ws');

const config = require('./config');
const { isOriginAllowed } = require('./origin-policy');
const { ensureUploadDirectory, handleHttpRequest } = require('./upload');

let nextConnectionId = 1;

function timestamp() {
  return new Date().toISOString();
}

function log(connectionId, message, details) {
  const suffix = details === undefined ? '' : ` ${JSON.stringify(details)}`;
  console.log(`[${timestamp()}] [connection ${connectionId}] ${message}${suffix}`);
}

function sendJson(ws, object) {
  if (ws.readyState === WebSocket.OPEN) {
    ws.send(JSON.stringify(object));
  }
}

function sendGatewayError(ws, message) {
  sendJson(ws, {
    type: 'gateway_error',
    message
  });
}

function closeWebSocket(ws, code, reason) {
  if (ws.readyState === WebSocket.OPEN || ws.readyState === WebSocket.CONNECTING) {
    ws.close(code, reason);
  }
}

function parseBrowserRequest(data, isBinary) {
  if (isBinary) {
    return {
      error: 'binary WebSocket messages are not supported'
    };
  }

  const text = data.toString('utf8').trim();
  if (text === '') {
    return {
      error: 'empty WebSocket message'
    };
  }

  let object;
  try {
    object = JSON.parse(text);
  } catch (error) {
    return {
      error: `invalid JSON: ${error.message}`
    };
  }

  if (object === null || Array.isArray(object) || typeof object !== 'object') {
    return {
      error: 'WebSocket message must be a JSON object'
    };
  }

  if (typeof object.type !== 'string' || object.type.trim() === '') {
    return {
      error: 'JSON object must include a string type field'
    };
  }

  return {
    line: `${JSON.stringify(object)}\n`
  };
}

function attachBridge(ws, request, runtimeConfig) {
  const connectionId = nextConnectionId++;
  const peer = request.socket.remoteAddress || 'unknown';
  const tcp = net.createConnection({
    host: runtimeConfig.tcp.host,
    port: runtimeConfig.tcp.port
  });
  const decoder = new StringDecoder('utf8');
  const queuedLines = [];

  let tcpReady = false;
  let tcpBuffer = '';
  let wsClosed = false;

  log(connectionId, 'browser connected', { peer });

  function writeToTcp(line) {
    if (Buffer.byteLength(line, 'utf8') > runtimeConfig.tcp.maxLineBytes) {
      sendGatewayError(ws, 'request line is too large');
      return;
    }

    if (!tcpReady) {
      if (queuedLines.length >= runtimeConfig.gateway.maxQueuedMessages) {
        sendGatewayError(ws, 'gateway TCP connection is not ready');
        return;
      }
      queuedLines.push(line);
      return;
    }

    tcp.write(line);
  }

  function flushQueuedLines() {
    while (queuedLines.length > 0 && tcpReady) {
      tcp.write(queuedLines.shift());
    }
  }

  function handleTcpText(text) {
    tcpBuffer += text;

    while (true) {
      const newlineIndex = tcpBuffer.indexOf('\n');
      if (newlineIndex < 0) {
        break;
      }

      let line = tcpBuffer.slice(0, newlineIndex);
      tcpBuffer = tcpBuffer.slice(newlineIndex + 1);
      if (line.endsWith('\r')) {
        line = line.slice(0, -1);
      }

      if (line.trim() !== '' && ws.readyState === WebSocket.OPEN) {
        ws.send(line);
      }
    }

    if (Buffer.byteLength(tcpBuffer, 'utf8') > runtimeConfig.tcp.maxLineBytes) {
      sendGatewayError(ws, 'response line from TCP server is too large');
      tcp.destroy();
      closeWebSocket(ws, 1011, 'TCP response line too large');
    }
  }

  ws.on('message', (data, isBinary) => {
    const parsed = parseBrowserRequest(data, isBinary);
    if (parsed.error) {
      sendGatewayError(ws, parsed.error);
      log(connectionId, 'rejected browser message', { error: parsed.error });
      return;
    }

    writeToTcp(parsed.line);
  });

  ws.on('close', (code, reason) => {
    wsClosed = true;
    log(connectionId, 'browser disconnected', {
      code,
      reason: reason.toString()
    });

    if (!tcp.destroyed) {
      tcp.end();
    }
  });

  ws.on('error', (error) => {
    log(connectionId, 'WebSocket error', { error: error.message });
    if (!tcp.destroyed) {
      tcp.destroy();
    }
  });

  tcp.on('connect', () => {
    tcpReady = true;
    tcp.setKeepAlive(true);
    log(connectionId, 'connected to TCP chat server', {
      host: runtimeConfig.tcp.host,
      port: runtimeConfig.tcp.port
    });
    flushQueuedLines();
  });

  tcp.on('data', (chunk) => {
    handleTcpText(decoder.write(chunk));
  });

  tcp.on('end', () => {
    const rest = decoder.end();
    if (rest !== '') {
      handleTcpText(rest);
    }
  });

  tcp.on('error', (error) => {
    log(connectionId, 'TCP error', { error: error.message });
    sendGatewayError(ws, `TCP chat server error: ${error.message}`);
  });

  tcp.on('close', (hadError) => {
    tcpReady = false;
    log(connectionId, 'TCP connection closed', { hadError });

    if (!wsClosed) {
      closeWebSocket(ws, hadError ? 1011 : 1000, 'TCP chat server connection closed');
    }
  });
}

function rejectUpgrade(socket, statusCode, statusText) {
  socket.write(
    `HTTP/1.1 ${statusCode} ${statusText}\r\nConnection: close\r\nContent-Length: 0\r\n\r\n`
  );
  socket.destroy();
}

function createGateway(runtimeConfig = config) {
  const heartbeatIntervalMs =
    runtimeConfig.websocket.heartbeatIntervalMs || 30 * 1000;
  const heartbeatTimeoutMs =
    runtimeConfig.websocket.heartbeatTimeoutMs || 60 * 1000;
  let heartbeatTimer = null;
  const wss = new WebSocketServer({
    noServer: true,
    maxPayload: runtimeConfig.websocket.maxPayloadBytes
  });

  wss.on('connection', (ws, request) => {
    ws.lastPongAt = Date.now();
    ws.heartbeatPeer = request.socket.remoteAddress || 'unknown';
    ws.on('pong', () => {
      ws.lastPongAt = Date.now();
    });
    attachBridge(ws, request, runtimeConfig);
  });

  const server = http.createServer((request, response) => {
    handleHttpRequest(request, response, runtimeConfig).catch((error) => {
      console.error(`[${timestamp()}] HTTP gateway error: ${error.message}`);
      if (!response.headersSent) {
        response.writeHead(500, {
          'Content-Type': 'application/json; charset=utf-8'
        });
      }
      response.end(JSON.stringify({ error: 'internal gateway error' }));
    });
  });

  server.on('upgrade', (request, socket, head) => {
    let pathname;
    try {
      pathname = new URL(request.url, 'http://localhost').pathname;
    } catch {
      rejectUpgrade(socket, 400, 'Bad Request');
      return;
    }
    if (pathname !== '/' && pathname !== '/ws') {
      rejectUpgrade(socket, 404, 'Not Found');
      return;
    }

    const origin = request.headers.origin;
    if (!isOriginAllowed(origin, runtimeConfig.websocket.allowedOrigins)) {
      console.warn(`[${timestamp()}] rejected WebSocket upgrade ${JSON.stringify({
        peer: request.socket.remoteAddress || 'unknown',
        originPresent: typeof origin === 'string'
      })}`);
      rejectUpgrade(socket, 403, 'Forbidden');
      return;
    }

    wss.handleUpgrade(request, socket, head, (ws) => {
      wss.emit('connection', ws, request);
    });
  });

  server.on('error', (error) => {
    console.error(`[${timestamp()}] Gateway server error: ${error.message}`);
  });

  wss.on('error', (error) => {
    console.error(`[${timestamp()}] WebSocket gateway error: ${error.message}`);
  });

  async function start() {
    await ensureUploadDirectory(runtimeConfig);
    return new Promise((resolve, reject) => {
      const onStartupError = (error) => reject(error);
      server.once('error', onStartupError);
      server.listen(runtimeConfig.websocket.port, runtimeConfig.websocket.host, () => {
        server.removeListener('error', onStartupError);
        const address = server.address();
        console.log(
          `[${timestamp()}] WebSocket/HTTP gateway listening on http://${runtimeConfig.websocket.host}:${address.port}`
        );
        console.log(
          `[${timestamp()}] Forwarding browser sessions to tcp://${runtimeConfig.tcp.host}:${runtimeConfig.tcp.port}`
        );
        console.log(
          `[${timestamp()}] Uploads stored in ${runtimeConfig.http.uploadDir} (limit ${runtimeConfig.http.maxUploadBytes} bytes)`
        );
        heartbeatTimer = setInterval(() => {
          const now = Date.now();
          for (const client of wss.clients) {
            if (now - client.lastPongAt > heartbeatTimeoutMs) {
              console.warn(`[${timestamp()}] WebSocket heartbeat timeout ${JSON.stringify({
                peer: client.heartbeatPeer
              })}`);
              client.terminate();
              continue;
            }
            if (client.readyState === WebSocket.OPEN) {
              client.ping();
            }
          }
        }, heartbeatIntervalMs);
        heartbeatTimer.unref();
        resolve(address);
      });
    });
  }

  function close() {
    if (heartbeatTimer !== null) {
      clearInterval(heartbeatTimer);
      heartbeatTimer = null;
    }
    for (const client of wss.clients) {
      client.terminate();
    }
    return new Promise((resolve) => {
      wss.close(() => server.close(resolve));
    });
  }

  return { close, server, start, wss };
}

if (require.main === module) {
  const gateway = createGateway(config);
  process.on('SIGINT', () => {
    console.log(`\n[${timestamp()}] Shutting down WebSocket gateway`);
    gateway.close().then(() => process.exit(0));
  });

  gateway.start().catch((error) => {
    console.error(`[${timestamp()}] Failed to start gateway: ${error.message}`);
    process.exit(1);
  });
}

module.exports = {
  createGateway,
  parseBrowserRequest
};
