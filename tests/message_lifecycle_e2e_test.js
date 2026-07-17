'use strict';

const assert = require('node:assert/strict');
const net = require('node:net');

const host = process.env.CHAT_TEST_HOST || '127.0.0.1';
const port = Number(process.env.CHAT_TEST_PORT || '8888');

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
    await this.waitFor((message) => message.type === 'ok');
  }

  onData(chunk) {
    this.buffer += chunk;
    while (true) {
      const newline = this.buffer.indexOf('\n');
      if (newline < 0) return;
      const line = this.buffer.slice(0, newline).trim();
      this.buffer = this.buffer.slice(newline + 1);
      if (!line) continue;
      const message = JSON.parse(line);
      const index = this.waiters.findIndex((waiter) => waiter.predicate(message));
      if (index >= 0) {
        const [waiter] = this.waiters.splice(index, 1);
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
    const queued = this.messages.findIndex(predicate);
    if (queued >= 0) return Promise.resolve(this.messages.splice(queued, 1)[0]);
    return new Promise((resolve, reject) => {
      const waiter = {
        predicate,
        resolve,
        timer: setTimeout(() => {
          this.waiters = this.waiters.filter((item) => item !== waiter);
          reject(new Error(`${this.name} timed out waiting for a message`));
        }, timeoutMs)
      };
      this.waiters.push(waiter);
    });
  }

  close() {
    if (this.socket) this.socket.destroy();
    this.socket = null;
  }
}

async function registerAndLogin(client, username, password) {
  client.send({ type: 'register', username, display_name: username, password });
  assert.equal((await client.waitFor((m) => m.type === 'register_result')).success,
               'true');
  client.send({ type: 'login', username, password });
  const result = await client.waitFor((m) => m.type === 'login_result');
  assert.equal(result.success, 'true');
  return result.token;
}

async function login(client, username, password) {
  client.send({ type: 'login', username, password });
  const result = await client.waitFor((m) => m.type === 'login_result');
  assert.equal(result.success, 'true');
  return result.token;
}

async function main() {
  const suffix = `${process.pid}_${Date.now()}`;
  const aliceName = `phase6_alice_${suffix}`;
  const bobName = `phase6_bob_${suffix}`;
  const password = 'phase6-test-password';
  const clients = [];
  const makeClient = async (name) => {
    const client = new JsonLineClient(name);
    clients.push(client);
    await client.connect();
    return client;
  };

  try {
    const alice = await makeClient('alice-device-1');
    const bob = await makeClient('bob-device-1');
    const aliceToken = await registerAndLogin(alice, aliceName, password);
    await registerAndLogin(bob, bobName, password);

    const incoming = bob.waitFor((m) => m.type === 'friend_request_received');
    alice.send({ type: 'send_friend_request', target: bobName });
    await alice.waitFor((m) => m.type === 'friend_request_result' && m.action === 'sent');
    const request = await incoming;
    bob.send({ type: 'accept_friend_request', request_id: request.request_id });
    await Promise.all([
      alice.waitFor((m) => m.type === 'friend_request_result' && m.action === 'accepted'),
      bob.waitFor((m) => m.type === 'friend_request_result' && m.action === 'accepted')
    ]);

    const bobSecond = await makeClient('bob-device-2');
    await login(bobSecond, bobName, password);

    const firstClientId = '61111111-1111-4111-8111-111111111111';
    alice.send({
      type: 'private',
      target: bobName,
      message: 'phase 6 lifecycle',
      client_message_id: firstClientId
    });
    const [firstOnBob, firstOnBobSecond, firstAck] = await Promise.all([
      bob.waitFor((m) => m.type === 'private' && m.client_message_id === firstClientId),
      bobSecond.waitFor((m) => m.type === 'private' && m.client_message_id === firstClientId),
      alice.waitFor((m) => m.type === 'ok' && m.client_message_id === firstClientId)
    ]);
    assert.equal(firstAck.persistence_status, 'stored');
    assert.equal(firstAck.idempotent_replay, 'false');
    assert.equal(firstOnBob.id, firstAck.id);
    assert.equal(firstOnBobSecond.id, firstAck.id);

    bob.send({ type: 'message_delivered', message_id: firstAck.id });
    assert.equal((await alice.waitFor(
      (m) => m.type === 'message_receipt' && m.message_id === firstAck.id &&
        m.delivered_device_count === '1'
    )).read, 'false');
    bobSecond.send({ type: 'message_delivered', message_id: firstAck.id });
    await alice.waitFor(
      (m) => m.type === 'message_receipt' && m.message_id === firstAck.id &&
        m.delivered_device_count === '2'
    );
    bobSecond.send({ type: 'message_read', message_id: firstAck.id });
    assert.equal((await alice.waitFor(
      (m) => m.type === 'message_receipt' && m.message_id === firstAck.id &&
        m.read === 'true'
    )).delivered_device_count, '2');

    const retryClientId = '62222222-2222-4222-8222-222222222222';
    alice.send({
      type: 'private',
      target: bobName,
      message: 'response may be lost',
      client_message_id: retryClientId
    });
    await Promise.all([
      bob.waitFor((m) => m.type === 'private' && m.client_message_id === retryClientId),
      bobSecond.waitFor((m) => m.type === 'private' && m.client_message_id === retryClientId)
    ]);
    alice.close();

    const aliceRetry = await makeClient('alice-device-reconnected');
    aliceRetry.send({ type: 'authenticate', token: aliceToken });
    assert.equal((await aliceRetry.waitFor((m) => m.type === 'login_result')).success,
                 'true');
    aliceRetry.send({
      type: 'private',
      target: bobName,
      message: 'response may be lost',
      client_message_id: retryClientId
    });
    const retryAck = await aliceRetry.waitFor(
      (m) => m.type === 'ok' && m.client_message_id === retryClientId
    );
    assert.equal(retryAck.idempotent_replay, 'true');
    assert.equal(retryAck.fanout_status, 'not_attempted_idempotent_replay');
    await new Promise((resolve) => setTimeout(resolve, 250));
    assert.equal(bob.messages.filter(
      (m) => m.type === 'private' && m.client_message_id === retryClientId
    ).length, 0);

    bob.send({
      type: 'private',
      target: aliceName,
      message: 'reply to first',
      client_message_id: firstClientId,
      reply_to_message_id: firstAck.id
    });
    const reply = await aliceRetry.waitFor(
      (m) => m.type === 'private' && m.message === 'reply to first'
    );
    assert.equal(reply.reply_to_message_id, firstAck.id);
    assert.equal(reply.reply_sender, aliceName);
    assert.equal(reply.reply_preview, 'phase 6 lifecycle');

    bob.send({ type: 'recall_message', message_id: firstAck.id });
    assert.match((await bob.waitFor((m) => m.type === 'error')).message,
                 /only the sender/);
    aliceRetry.send({ type: 'recall_message', message_id: firstAck.id });
    await Promise.all([
      aliceRetry.waitFor((m) => m.type === 'message_recalled' && m.message_id === firstAck.id),
      bob.waitFor((m) => m.type === 'message_recalled' && m.message_id === firstAck.id),
      bobSecond.waitFor((m) => m.type === 'message_recalled' && m.message_id === firstAck.id)
    ]);

    bob.send({ type: 'history_private', peer: aliceName, limit: '50' });
    const history = await bob.waitFor((m) => m.type === 'history_private_result');
    const recalled = history.messages.find((m) => String(m.id) === String(firstAck.id));
    const storedReply = history.messages.find((m) => String(m.id) === String(reply.id));
    assert.equal(recalled.content, '');
    assert.notEqual(Number(recalled.recalled_at), 0);
    assert.equal(storedReply.reply_recalled, true);
    assert.equal(storedReply.reply_preview, '');

    console.log('phase 6 message lifecycle e2e passed');
  } finally {
    for (const client of clients) client.close();
  }
}

main().catch((error) => {
  console.error(error.stack || error.message);
  process.exitCode = 1;
});
