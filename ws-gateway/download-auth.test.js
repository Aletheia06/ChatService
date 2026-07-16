'use strict';

const assert = require('node:assert/strict');
const test = require('node:test');

const {
  createSignedDownloadPath,
  verifySignedDownload
} = require('./download-auth');

const secret = 'phase-05-download-signing-test-secret';
const fileId = '11111111-1111-4111-8111-111111111111';
const filename = `${fileId}.png`;

test('short-lived download capabilities reject expiry and tampering', () => {
  const grant = createSignedDownloadPath({
    publicUploadBase: '/uploads',
    fileId,
    filename,
    secret,
    ttlSeconds: 60,
    nowSeconds: 1000
  });

  assert.equal(grant.expiresAt, 1060);
  assert.equal(grant.url.includes('token='), false);
  const url = new URL(grant.url, 'http://localhost');
  assert.equal(verifySignedDownload({ url, filename, secret, nowSeconds: 1059 }), true);
  assert.equal(verifySignedDownload({ url, filename, secret, nowSeconds: 1060 }), false);
  assert.equal(verifySignedDownload({ url, filename, secret, nowSeconds: 1061 }), false);
  assert.equal(
    verifySignedDownload({
      url,
      filename: `${fileId}.jpg`,
      secret,
      nowSeconds: 1059
    }),
    false
  );
  url.searchParams.set('signature', '0'.repeat(64));
  assert.equal(verifySignedDownload({ url, filename, secret, nowSeconds: 1059 }), false);
});
