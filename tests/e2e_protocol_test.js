'use strict';

const assert = require('node:assert/strict');
const net = require('node:net');

const host = process.env.CHAT_TEST_HOST || '127.0.0.1';
const port = Number.parseInt(process.env.CHAT_TEST_PORT || '8888', 10);
const uploadBase = process.env.CHAT_TEST_UPLOAD_BASE || '';
const internalSecret = process.env.CHATSERVICE_INTERNAL_SECRET || '';
const requireHttpUpload = process.env.CHAT_TEST_REQUIRE_HTTP_UPLOAD === '1';

class JsonLineClient {
  constructor(name) {
    this.name = name;
    this.socket = null;
    this.buffer = '';
    this.messages = [];
    this.waiters = [];
  }

  async connect() {
    this.socket = net.createConnection({ host, port });
    this.socket.setEncoding('utf8');
    this.socket.on('data', (chunk) => this.onData(chunk));
    await new Promise((resolve, reject) => {
      this.socket.once('connect', resolve);
      this.socket.once('error', reject);
    });
    await this.waitFor((message) => message.type === 'ok' && message.message === 'connected');
  }

  onData(chunk) {
    this.buffer += chunk;
    while (true) {
      const newline = this.buffer.indexOf('\n');
      if (newline < 0) {
        return;
      }
      const line = this.buffer.slice(0, newline).trim();
      this.buffer = this.buffer.slice(newline + 1);
      if (!line) {
        continue;
      }
      const message = JSON.parse(line);
      const waiterIndex = this.waiters.findIndex((waiter) => waiter.predicate(message));
      if (waiterIndex >= 0) {
        const [waiter] = this.waiters.splice(waiterIndex, 1);
        clearTimeout(waiter.timer);
        waiter.resolve(message);
      } else {
        this.messages.push(message);
      }
    }
  }

  send(message) {
    this.socket.write(`${JSON.stringify(message)}\n`);
  }

  waitFor(predicate, timeoutMs = 5000) {
    const queuedIndex = this.messages.findIndex(predicate);
    if (queuedIndex >= 0) {
      return Promise.resolve(this.messages.splice(queuedIndex, 1)[0]);
    }
    return new Promise((resolve, reject) => {
      const waiter = {
        predicate,
        resolve,
        timer: setTimeout(() => {
          this.waiters = this.waiters.filter((item) => item !== waiter);
          reject(new Error(`${this.name} timed out waiting for a server message`));
        }, timeoutMs)
      };
      this.waiters.push(waiter);
    });
  }

  close() {
    if (this.socket) {
      const socket = this.socket;
      this.socket = null;
      socket.end();
      socket.destroy();
    }
  }
}

async function main() {
  if (requireHttpUpload && !uploadBase) {
    throw new Error('CHAT_TEST_UPLOAD_BASE is required for the HTTP upload E2E');
  }
  const suffix = Date.now().toString(36);
  const aliceName = `alice_${suffix}`;
  const bobName = `bob_${suffix}`;
  const password = 'correct-horse-123';
  const clients = [];
  const createClient = (name) => {
    const client = new JsonLineClient(name);
    clients.push(client);
    return client;
  };
  const alice = createClient('alice');
  const bob = createClient('bob');

  try {
    await Promise.all([alice.connect(), bob.connect()]);

    alice.send({
      type: 'register',
      username: aliceName,
      display_name: 'Alice',
      password
    });
    assert.equal((await alice.waitFor((m) => m.type === 'register_result')).success, 'true');
    bob.send({
      type: 'register',
      username: bobName,
      display_name: 'Bob',
      password
    });
    assert.equal((await bob.waitFor((m) => m.type === 'register_result')).success, 'true');

    const wrong = createClient('wrong-password');
    await wrong.connect();
    wrong.send({ type: 'login', username: aliceName, password: 'wrong-password' });
    assert.equal((await wrong.waitFor((m) => m.type === 'login_result')).success, 'false');
    wrong.close();

    alice.send({ type: 'login', username: aliceName, password });
    const aliceLogin = await alice.waitFor((m) => m.type === 'login_result');
    assert.equal(aliceLogin.success, 'true');
    assert.equal(aliceLogin.token.length, 64);

    bob.send({ type: 'login', username: bobName, password });
    const bobLogin = await bob.waitFor((m) => m.type === 'login_result');
    assert.equal(bobLogin.success, 'true');

    const bobRequest = bob.waitFor((m) => m.type === 'friend_request_received');
    alice.send({ type: 'send_friend_request', target: bobName.toUpperCase() });
    const requestResult = await alice.waitFor((m) => m.type === 'friend_request_result');
    assert.equal(requestResult.action, 'sent');
    assert.equal(requestResult.target, bobName);
    const request = await bobRequest;
    assert.equal(request.from_username, aliceName);

    alice.send({ type: 'friend_requests' });
    const outgoingRequests = await alice.waitFor((m) => m.type === 'friend_requests');
    assert.equal(outgoingRequests.requests.length, 1);
    assert.equal(outgoingRequests.requests[0].direction, 'outgoing');
    assert.equal(outgoingRequests.requests[0].to_username, bobName);

    bob.send({ type: 'friend_requests' });
    const incomingRequests = await bob.waitFor((m) => m.type === 'friend_requests');
    assert.equal(incomingRequests.requests.length, 1);
    assert.equal(incomingRequests.requests[0].direction, 'incoming');
    assert.equal(incomingRequests.requests[0].from_username, aliceName);

    const aliceAccepted = alice.waitFor(
      (m) => m.type === 'friend_request_result' && m.action === 'accepted'
    );
    bob.send({ type: 'accept_friend_request', request_id: request.request_id });
    assert.equal((await bob.waitFor(
      (m) => m.type === 'friend_request_result' && m.action === 'accepted'
    )).peer, aliceName);
    assert.equal((await aliceAccepted).peer, bobName);

    const [aliceFriends, bobFriends] = await Promise.all([
      alice.waitFor((m) => m.type === 'friends'),
      bob.waitFor((m) => m.type === 'friends')
    ]);
    assert.equal(aliceFriends.friends[0].username, bobName);
    assert.equal(aliceFriends.friends[0].online, true);
    assert.equal(bobFriends.friends[0].username, aliceName);
    assert.equal(bobFriends.friends[0].online, true);

    const secondAlice = createClient('second-alice-device');
    await secondAlice.connect();
    secondAlice.send({ type: 'login', username: aliceName, password });
    const secondAliceLogin = await secondAlice.waitFor((m) => m.type === 'login_result');
    assert.equal(secondAliceLogin.success, 'true');
    assert.notEqual(secondAliceLogin.token, aliceLogin.token);

    alice.send({ type: 'logout' });
    assert.equal((await alice.waitFor((m) => m.type === 'logout_result')).success, 'true');

    secondAlice.send({ type: 'friends' });
    const secondDeviceFriends = await secondAlice.waitFor((m) => m.type === 'friends');
    assert.equal(secondDeviceFriends.friends[0].username, bobName);

    bob.send({ type: 'friends' });
    const friendsAfterOneLogout = await bob.waitFor((m) => m.type === 'friends');
    assert.equal(friendsAfterOneLogout.friends[0].online, true);

    const revokedFirstToken = createClient('revoked-first-device-token');
    await revokedFirstToken.connect();
    revokedFirstToken.send({ type: 'authenticate', token: aliceLogin.token });
    await revokedFirstToken.waitFor(
      (m) => m.type === 'error' && m.message.includes('invalid or expired')
    );
    revokedFirstToken.close();

    const bobOffline = bob.waitFor(
      (m) => m.type === 'friend_offline' && m.username === aliceName
    );
    secondAlice.close();
    await bobOffline;

    const restoredAlice = createClient('restored-alice');
    await restoredAlice.connect();
    const bobOnline = bob.waitFor(
      (m) => m.type === 'friend_online' && m.username === aliceName
    );
    restoredAlice.send({ type: 'authenticate', token: secondAliceLogin.token });
    assert.equal((await restoredAlice.waitFor((m) => m.type === 'login_result')).success, 'true');
    await bobOnline;

    const privateMessage = bob.waitFor(
      (m) => m.type === 'private' && m.from === aliceName
    );
    const privateAck = restoredAlice.waitFor(
      (m) => m.type === 'ok' && m.target === bobName && m.id
    );
    restoredAlice.send({ type: 'private', target: bobName, message: 'hello from e2e',
      client_message_id: `e2e-private-${suffix}` });
    assert.equal((await privateMessage).message, 'hello from e2e');
    const privateResult = await privateAck;
    assert.equal(privateResult.persistence_status, 'stored');
    assert.equal(privateResult.fanout_status, 'attempted');

    const metadataClient = createClient('metadata');
    await metadataClient.connect();
    const forgedFileId = '22222222-2222-4222-8222-222222222222';
    metadataClient.send({
      type: 'register_file',
      token: secondAliceLogin.token,
      file_id: forgedFileId,
      original_filename: 'photo.png',
      stored_filename: `${forgedFileId}.png`,
      mime_type: 'image/png',
      size: '4',
      url: `/uploads/${forgedFileId}.png`,
      checksum: 'a'.repeat(64)
    });
    await metadataClient.waitFor(
      (m) => m.type === 'error' && m.message.includes('upload gateway')
    );

    let fileId;
    if (uploadBase) {
      const form = new FormData();
      form.append('file', new Blob([Buffer.from([1, 2, 3, 4])], {
        type: 'image/png'
      }), 'photo.png');
      const uploadResponse = await fetch(`${uploadBase}/api/upload`, {
        method: 'POST',
        headers: { Authorization: `Bearer ${secondAliceLogin.token}` },
        body: form
      });
      const metadata = await uploadResponse.json();
      assert.equal(uploadResponse.status, 201, JSON.stringify(metadata));
      assert.equal(metadata.mime_type, 'image/png');
      assert.equal(metadata.size, '4');
      fileId = metadata.file_id;

      const unsignedDownload = await fetch(new URL(metadata.url, uploadBase));
      assert.equal(unsignedDownload.status, 403);
    } else {
      assert.ok(internalSecret.length >= 32, 'CHATSERVICE_INTERNAL_SECRET is required');
      fileId = '11111111-1111-4111-8111-111111111111';
      metadataClient.send({
        type: 'register_file',
        token: secondAliceLogin.token,
        internal_secret: internalSecret,
        file_id: fileId,
        original_filename: 'photo.png',
        stored_filename: `${fileId}.png`,
        mime_type: 'image/png',
        size: '4',
        url: `/uploads/${fileId}.png`,
        checksum: 'a'.repeat(64)
      });
      assert.equal(
        (await metadataClient.waitFor((m) => m.type === 'file_metadata')).success,
        'true'
      );
    }
    metadataClient.close();

    const imageMessage = bob.waitFor(
      (m) => m.type === 'image_message' && m.file_id === fileId
    );
    const fileAck = restoredAlice.waitFor(
      (m) => m.type === 'ok' && m.target === bobName && m.id
    );
    restoredAlice.send({ type: 'image_message', target: bobName, file_id: fileId,
      client_message_id: `e2e-image-${suffix}` });
    assert.equal((await imageMessage).original_filename, 'photo.png');
    const fileResult = await fileAck;
    assert.equal(fileResult.persistence_status, 'stored');
    assert.equal(fileResult.fanout_status, 'attempted');
    assert.equal(fileResult.file_id, fileId);

    if (uploadBase) {
      for (const token of [secondAliceLogin.token, bobLogin.token]) {
        const grantResponse = await fetch(
          `${uploadBase}/api/files/${fileId}/download-url`,
          {
            method: 'POST',
            headers: { Authorization: `Bearer ${token}` }
          }
        );
        const grant = await grantResponse.json();
        assert.equal(grantResponse.status, 200, JSON.stringify(grant));
        assert.equal(grant.file_id, fileId);
        assert.equal(grant.url.includes(token), false);
        const downloadResponse = await fetch(new URL(grant.url, uploadBase));
        assert.equal(downloadResponse.status, 200);
        assert.deepEqual(
          Buffer.from(await downloadResponse.arrayBuffer()),
          Buffer.from([1, 2, 3, 4])
        );
      }

      const deniedGrant = await fetch(
        `${uploadBase}/api/files/${fileId}/download-url`,
        {
          method: 'POST',
          headers: { Authorization: `Bearer ${'f'.repeat(64)}` }
        }
      );
      assert.equal(deniedGrant.status, 403);
    }

    const callInvite = bob.waitFor(
      (m) => m.type === 'call_invite' && m.from === aliceName
    );
    restoredAlice.send({
      type: 'call_invite',
      to: bobName,
      call_id: `call-${suffix}`,
      media: 'video'
    });
    const invite = await callInvite;
    const rejected = restoredAlice.waitFor(
      (m) => m.type === 'call_reject' && m.call_id === invite.call_id
    );
    bob.send({
      type: 'call_reject',
      to: aliceName,
      call_id: invite.call_id,
      reason: 'e2e'
    });
    await rejected;

    const aliceSeesBobOffline = restoredAlice.waitFor(
      (m) => m.type === 'friend_offline' && m.username === bobName
    );
    bob.close();
    await aliceSeesBobOffline;

    const offlinePrivateAck = restoredAlice.waitFor(
      (m) => m.type === 'ok' && m.target === bobName && m.id
    );
    restoredAlice.send({
      type: 'private',
      target: bobName,
      message: 'persist while recipient is offline',
      client_message_id: `e2e-offline-${suffix}`
    });
    const offlinePrivateResult = await offlinePrivateAck;
    assert.equal(offlinePrivateResult.persistence_status, 'stored');
    assert.equal(
      offlinePrivateResult.fanout_status,
      'not_attempted_no_connection'
    );

    const restoredBob = createClient('restored-bob');
    await restoredBob.connect();
    const aliceSeesBobOnline = restoredAlice.waitFor(
      (m) => m.type === 'friend_online' && m.username === bobName
    );
    restoredBob.send({ type: 'authenticate', token: bobLogin.token });
    assert.equal(
      (await restoredBob.waitFor((m) => m.type === 'login_result')).success,
      'true'
    );
    await aliceSeesBobOnline;

    const bobRemoved = restoredBob.waitFor(
      (m) => m.type === 'friend_request_result' && m.action === 'removed'
    );
    restoredAlice.send({ type: 'remove_friend', target: bobName.toUpperCase() });
    const removed = await restoredAlice.waitFor(
      (m) => m.type === 'friend_request_result' && m.action === 'removed'
    );
    assert.equal(removed.peer, bobName);
    assert.equal((await bobRemoved).peer, aliceName);

    const deniedPrivate = restoredAlice.waitFor(
      (m) => m.type === 'error' && m.message.includes('accepted friends')
    );
    restoredAlice.send({ type: 'private', target: bobName, message: 'must be denied',
      client_message_id: `e2e-denied-${suffix}` });
    await deniedPrivate;

    const loggedOut = restoredAlice.waitFor((m) => m.type === 'logout_result');
    restoredAlice.send({ type: 'logout' });
    assert.equal((await loggedOut).success, 'true');

    const duplicateLogout = restoredAlice.waitFor(
      (m) => m.type === 'error' && m.message.includes('not logged in')
    );
    restoredAlice.send({ type: 'logout' });
    await duplicateLogout;

    const revokedSession = createClient('revoked-session');
    await revokedSession.connect();
    revokedSession.send({ type: 'authenticate', token: secondAliceLogin.token });
    const revokedError = await revokedSession.waitFor(
      (m) => m.type === 'error' && m.message.includes('invalid or expired')
    );
    assert.match(revokedError.message, /invalid or expired/);
    revokedSession.close();

    console.log('ChatService protocol E2E passed');
  } finally {
    for (const client of clients) {
      client.close();
    }
  }
}

if (require.main === module) {
  main().catch((error) => {
    console.error(error);
    process.exitCode = 1;
  });
}

module.exports = { main };
