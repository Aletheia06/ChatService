'use strict';

const crypto = require('node:crypto');
const fs = require('node:fs');
const net = require('node:net');
const path = require('node:path');

const Busboy = require('busboy');
const {
  createSignedDownloadPath,
  verifySignedDownload
} = require('./download-auth');

const MIME_EXTENSIONS = new Map([
  ['image/jpeg', '.jpg'],
  ['image/png', '.png'],
  ['image/gif', '.gif'],
  ['image/webp', '.webp'],
  ['application/pdf', '.pdf'],
  ['text/plain', '.txt'],
  ['application/zip', '.zip'],
  ['application/x-zip-compressed', '.zip'],
  ['application/vnd.openxmlformats-officedocument.wordprocessingml.document', '.docx'],
  ['application/vnd.openxmlformats-officedocument.spreadsheetml.sheet', '.xlsx'],
  ['application/vnd.openxmlformats-officedocument.presentationml.presentation', '.pptx']
]);

function jsonResponse(response, status, body, corsOrigin) {
  response.writeHead(status, {
    'Access-Control-Allow-Origin': corsOrigin,
    'Cache-Control': 'no-store',
    'Content-Type': 'application/json; charset=utf-8',
    'X-Content-Type-Options': 'nosniff'
  });
  response.end(JSON.stringify(body));
}

function bearerToken(request) {
  const authorization = request.headers.authorization || '';
  const match = /^Bearer ([A-Fa-f0-9]{64})$/.exec(authorization);
  return match ? match[1] : '';
}

function requestBackend(config, payload) {
  return new Promise((resolve, reject) => {
    const socket = net.createConnection({
      host: config.tcp.host,
      port: config.tcp.port
    });
    let buffer = '';
    let settled = false;

    const timer = setTimeout(() => {
      if (!settled) {
        settled = true;
        socket.destroy();
        reject(new Error('chat server request timed out'));
      }
    }, config.http.backendTimeoutMs);

    function finish(error, value) {
      if (settled) {
        return;
      }
      settled = true;
      clearTimeout(timer);
      socket.end();
      if (error) {
        reject(error);
      } else {
        resolve(value);
      }
    }

    socket.setEncoding('utf8');
    socket.on('connect', () => {
      socket.write(`${JSON.stringify(payload)}\n`);
    });
    socket.on('data', (chunk) => {
      buffer += chunk;
      while (true) {
        const newline = buffer.indexOf('\n');
        if (newline < 0) {
          break;
        }
        const line = buffer.slice(0, newline).trim();
        buffer = buffer.slice(newline + 1);
        if (!line) {
          continue;
        }
        let message;
        try {
          message = JSON.parse(line);
        } catch (error) {
          finish(new Error(`invalid chat server response: ${error.message}`));
          return;
        }
        if (message.type === 'ok' && message.message === 'connected') {
          continue;
        }
        finish(null, message);
        return;
      }
    });
    socket.on('error', (error) => finish(error));
    socket.on('close', () => {
      if (!settled) {
        finish(new Error('chat server closed the request'));
      }
    });
  });
}

function safeOriginalFilename(filename) {
  const normalized = path.basename(String(filename || 'upload'));
  return normalized.replace(/[\u0000-\u001f\u007f]/g, '').slice(0, 255) || 'upload';
}

function receiveUpload(request, config, token) {
  return new Promise((resolve, reject) => {
    let busboy;
    try {
      busboy = Busboy({
        headers: request.headers,
        limits: {
          fields: 0,
          files: 1,
          fileSize: config.http.maxUploadBytes
        }
      });
    } catch (error) {
      reject(new Error(`invalid multipart request: ${error.message}`));
      return;
    }

    let upload = null;
    let processing = null;
    let rejected = false;
    let activeFile = null;
    let activeOutput = null;

    function fail(error, stopStreams) {
      if (rejected) {
        return;
      }
      rejected = true;
      if (stopStreams) {
        request.unpipe(busboy);
        request.resume();
        if (activeFile && !activeFile.destroyed) {
          activeFile.destroy(error);
        }
        if (activeOutput && !activeOutput.destroyed) {
          activeOutput.destroy(error);
        }
        if (!busboy.destroyed) {
          busboy.destroy();
        }
      }
      const settledProcessing = processing === null
        ? Promise.resolve()
        : processing.catch(() => undefined);
      settledProcessing
        .then(() => removeUpload(upload))
        .then(() => reject(error));
    }

    busboy.on('file', (fieldName, file, info) => {
      if (fieldName !== 'file' || upload !== null) {
        file.resume();
        fail(new Error('exactly one file field named "file" is required'));
        return;
      }

      const mimeType = String(info.mimeType || '').toLowerCase();
      const extension = MIME_EXTENSIONS.get(mimeType);
      if (!extension) {
        file.resume();
        fail(new Error('file MIME type is not allowed'));
        return;
      }

      const fileId = crypto.randomUUID();
      const storedFilename = `${fileId}${extension}`;
      const finalPath = path.join(config.http.uploadDir, storedFilename);
      const tempPath = path.join(config.http.uploadDir, `.${fileId}.uploading`);
      const hash = crypto.createHash('sha256');
      const output = fs.createWriteStream(tempPath, {
        flags: 'wx',
        mode: 0o640
      });
      activeFile = file;
      activeOutput = output;
      let size = 0;
      let limited = false;

      upload = {
        fileId,
        token,
        originalFilename: safeOriginalFilename(info.filename),
        storedFilename,
        mimeType,
        finalPath,
        tempPath
      };

      processing = new Promise((resolveFile, rejectFile) => {
        file.on('data', (chunk) => {
          size += chunk.length;
          hash.update(chunk);
          if (!output.write(chunk)) {
            file.pause();
            output.once('drain', () => file.resume());
          }
        });
        file.on('limit', () => {
          limited = true;
        });
        file.on('error', rejectFile);
        output.on('error', rejectFile);
        file.on('end', () => {
          output.end(async () => {
            try {
              if (limited || size <= 0) {
                throw new Error(limited ? 'file exceeds upload size limit' : 'empty files are not allowed');
              }
              await fs.promises.rename(tempPath, finalPath);
              const published = await fs.promises.stat(finalPath);
              if (!published.isFile() || published.size !== size) {
                throw new Error('published upload does not match the received file');
              }
              resolveFile({
                ...upload,
                size,
                checksum: hash.digest('hex')
              });
            } catch (error) {
              rejectFile(error);
            }
          });
        });
      });
    });

    busboy.on('filesLimit', () => fail(new Error('only one file may be uploaded')));
    busboy.on('error', fail);
    busboy.on('close', async () => {
      if (rejected) {
        return;
      }
      if (!processing) {
        fail(new Error('multipart request did not contain a file'));
        return;
      }
      try {
        resolve(await processing);
      } catch (error) {
        fail(error);
      }
    });
    request.on('aborted', () => fail(new Error('upload request was aborted'), true));
    request.on('error', (error) => fail(error, true));
    request.pipe(busboy);
  });
}

async function removeUpload(upload) {
  for (const filename of [upload && upload.tempPath, upload && upload.finalPath]) {
    if (!filename) {
      continue;
    }
    try {
      await fs.promises.unlink(filename);
    } catch (error) {
      if (error.code !== 'ENOENT') {
        console.error(`Failed to remove upload ${filename}: ${error.message}`);
      }
    }
  }
}

async function handleUpload(request, response, config) {
  if (config.tcp.internalSecret.length < 32) {
    jsonResponse(response, 503, { error: 'upload service is not configured' }, config.http.corsOrigin);
    return;
  }

  const token = bearerToken(request);
  if (!token) {
    jsonResponse(response, 401, { error: 'valid bearer token required' }, config.http.corsOrigin);
    return;
  }

  let validation;
  try {
    validation = await requestBackend(config, {
      type: 'validate_session',
      token
    });
  } catch (error) {
    jsonResponse(response, 502, { error: error.message }, config.http.corsOrigin);
    return;
  }
  if (validation.type !== 'session_valid') {
    jsonResponse(response, 401, { error: validation.message || 'invalid session' }, config.http.corsOrigin);
    return;
  }

  let upload;
  try {
    upload = await receiveUpload(request, config, token);
    const url = `${config.http.publicUploadBase.replace(/\/$/, '')}/${upload.storedFilename}`;
    const metadata = await requestBackend(config, {
      type: 'register_file',
      token,
      internal_secret: config.tcp.internalSecret,
      file_id: upload.fileId,
      original_filename: upload.originalFilename,
      stored_filename: upload.storedFilename,
      mime_type: upload.mimeType,
      size: String(upload.size),
      url,
      checksum: upload.checksum
    });
    if (metadata.type !== 'file_metadata' || metadata.success !== 'true') {
      throw new Error(metadata.message || 'chat server rejected file metadata');
    }
    jsonResponse(response, 201, metadata, config.http.corsOrigin);
  } catch (error) {
    await removeUpload(upload);
    jsonResponse(response, 400, { error: error.message }, config.http.corsOrigin);
  }
}

async function handleDownloadGrant(request, response, config, fileId) {
  if (config.tcp.internalSecret.length < 32) {
    jsonResponse(response, 503, { error: 'file access service is not configured' }, config.http.corsOrigin);
    return;
  }
  const token = bearerToken(request);
  if (!token) {
    jsonResponse(response, 401, { error: 'valid bearer token required' }, config.http.corsOrigin);
    return;
  }

  let authorization;
  try {
    authorization = await requestBackend(config, {
      type: 'authorize_file_download',
      token,
      internal_secret: config.tcp.internalSecret,
      file_id: fileId
    });
  } catch (error) {
    console.error(`File authorization backend failed: ${error.message}`);
    jsonResponse(response, 502, { error: 'file access service unavailable' }, config.http.corsOrigin);
    return;
  }
  if (authorization.type !== 'file_download_authorized' ||
      authorization.success !== 'true' ||
      authorization.file_id !== fileId) {
    jsonResponse(response, 403, { error: 'file access denied' }, config.http.corsOrigin);
    return;
  }

  try {
    const grant = createSignedDownloadPath({
      publicUploadBase: config.http.publicUploadBase,
      fileId,
      filename: authorization.stored_filename,
      secret: config.tcp.internalSecret,
      ttlSeconds: config.http.downloadUrlTtlSeconds
    });
    jsonResponse(response, 200, {
      type: 'file_download_grant',
      file_id: fileId,
      original_filename: authorization.original_filename,
      mime_type: authorization.mime_type,
      size: authorization.size,
      url: grant.url,
      expires_at: String(grant.expiresAt)
    }, config.http.corsOrigin);
  } catch (error) {
    jsonResponse(response, 502, { error: 'invalid file authorization response' }, config.http.corsOrigin);
  }
}

async function serveUpload(request, response, config, url) {
  let filename;
  try {
    filename = decodeURIComponent(url.pathname.slice('/uploads/'.length));
  } catch (error) {
    jsonResponse(response, 403, { error: 'file access denied' }, config.http.corsOrigin);
    return;
  }
  if (!/^[0-9a-f-]{36}\.[a-z0-9]{1,8}$/.test(filename) ||
      path.basename(filename) !== filename ||
      !verifySignedDownload({
        url,
        filename,
        secret: config.tcp.internalSecret,
        ttlSeconds: config.http.downloadUrlTtlSeconds
      })) {
    jsonResponse(response, 403, { error: 'file access denied' }, config.http.corsOrigin);
    return;
  }

  const filePath = path.join(config.http.uploadDir, filename);
  try {
    const stat = await fs.promises.stat(filePath);
    if (!stat.isFile()) {
      throw new Error('not a file');
    }
    const extension = path.extname(filename);
    const mimeType = Array.from(MIME_EXTENSIONS.entries())
      .find((entry) => entry[1] === extension)?.[0] || 'application/octet-stream';
    response.writeHead(200, {
      'Access-Control-Allow-Origin': config.http.corsOrigin,
      'Cache-Control': 'no-store',
      'Content-Length': stat.size,
      'Content-Type': mimeType,
      'X-Content-Type-Options': 'nosniff'
    });
    fs.createReadStream(filePath).pipe(response);
  } catch (error) {
    jsonResponse(response, 404, { error: 'file not found' }, config.http.corsOrigin);
  }
}

async function handleHttpRequest(request, response, config) {
  const url = new URL(request.url, 'http://localhost');
  if (request.method === 'OPTIONS') {
    response.writeHead(204, {
      'Access-Control-Allow-Headers': 'Authorization, Content-Type',
      'Access-Control-Allow-Methods': 'GET, POST, OPTIONS',
      'Access-Control-Allow-Origin': config.http.corsOrigin,
      'Access-Control-Max-Age': '600'
    });
    response.end();
    return;
  }
  if (request.method === 'POST' && url.pathname === '/api/upload') {
    await handleUpload(request, response, config);
    return;
  }
  const downloadGrantMatch =
    /^\/api\/files\/([0-9a-f-]{36})\/download-url$/.exec(url.pathname);
  if (request.method === 'POST' && downloadGrantMatch) {
    await handleDownloadGrant(request, response, config, downloadGrantMatch[1]);
    return;
  }
  if (request.method === 'GET' && url.pathname.startsWith('/uploads/')) {
    await serveUpload(request, response, config, url);
    return;
  }
  jsonResponse(response, 404, { error: 'not found' }, config.http.corsOrigin);
}

async function ensureUploadDirectory(config) {
  await fs.promises.mkdir(config.http.uploadDir, {
    recursive: true,
    mode: 0o750
  });
}

module.exports = {
  ensureUploadDirectory,
  handleHttpRequest,
  requestBackend
};
