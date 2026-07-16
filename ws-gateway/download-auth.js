'use strict';

const crypto = require('node:crypto');

const FILE_ID_PATTERN = /^[0-9a-f]{8}-[0-9a-f]{4}-[1-5][0-9a-f]{3}-[89ab][0-9a-f]{3}-[0-9a-f]{12}$/;
const STORED_FILENAME_PATTERN = /^[0-9a-f-]{36}\.[a-z0-9]{1,8}$/;
const SIGNATURE_PATTERN = /^[0-9a-f]{64}$/;

function payload(fileId, filename, expiresAt) {
  return `chatservice-download-v1\n${fileId}\n${filename}\n${expiresAt}`;
}

function signature(fileId, filename, expiresAt, secret) {
  return crypto
    .createHmac('sha256', secret)
    .update(payload(fileId, filename, expiresAt))
    .digest('hex');
}

function validFileIdentity(fileId, filename) {
  return FILE_ID_PATTERN.test(fileId) &&
    STORED_FILENAME_PATTERN.test(filename) &&
    filename.startsWith(`${fileId}.`);
}

function createSignedDownloadPath({
  publicUploadBase,
  fileId,
  filename,
  secret,
  ttlSeconds,
  nowSeconds = Math.floor(Date.now() / 1000)
}) {
  if (secret.length < 32 || !validFileIdentity(fileId, filename)) {
    throw new Error('download signing is not configured for this file');
  }
  const ttl = Number(ttlSeconds);
  if (!Number.isInteger(ttl) || ttl <= 0 || ttl > 3600) {
    throw new Error('download URL TTL must be between 1 and 3600 seconds');
  }
  const expiresAt = nowSeconds + ttl;
  const query = new URLSearchParams({
    file_id: fileId,
    expires: String(expiresAt),
    signature: signature(fileId, filename, expiresAt, secret)
  });
  return {
    expiresAt,
    url: `${String(publicUploadBase).replace(/\/$/, '')}/${encodeURIComponent(filename)}?${query}`
  };
}

function verifySignedDownload({
  url,
  filename,
  secret,
  ttlSeconds = 300,
  nowSeconds = Math.floor(Date.now() / 1000)
}) {
  if (secret.length < 32) {
    return false;
  }
  const fileId = url.searchParams.get('file_id') || '';
  const expiresText = url.searchParams.get('expires') || '';
  const provided = url.searchParams.get('signature') || '';
  if (!validFileIdentity(fileId, filename) ||
      !/^\d{1,12}$/.test(expiresText) ||
      !SIGNATURE_PATTERN.test(provided)) {
    return false;
  }
  const expiresAt = Number(expiresText);
  if (!Number.isSafeInteger(expiresAt) ||
      expiresAt <= nowSeconds ||
      expiresAt > nowSeconds + Number(ttlSeconds)) {
    return false;
  }
  const expected = signature(fileId, filename, expiresAt, secret);
  return crypto.timingSafeEqual(
    Buffer.from(provided, 'hex'),
    Buffer.from(expected, 'hex')
  );
}

module.exports = {
  createSignedDownloadPath,
  verifySignedDownload
};
