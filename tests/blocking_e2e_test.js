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
      if (newline < 0) {
        return;
      }
      const line = this.buffer.slice(0, newline).trim();
      this.buffer = this.buffer.slice(newline + 1);
      if (!line) {
        continue;
      }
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
    if (queued >= 0) {
      return Promise.resolve(this.messages.splice(queued, 1)[0]);
    }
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
    if (this.socket) {
      this.socket.destroy();
      this.socket = null;
    }
  }
}

async function registerAndLogin(client, username, password) {
  client.send({
    type: 'register',
    username,
    display_name: username,
    password
  });
  assert.equal((await client.waitFor((m) => m.type === 'register_result')).success, 'true');
  client.send({ type: 'login', username, password });
  assert.equal((await client.waitFor((m) => m.type === 'login_result')).success, 'true');
}

async function expectError(client, request, pattern) {
  client.send(request);
  assert.match((await client.waitFor((m) => m.type === 'error')).message, pattern);
}

async function main() {
  const suffix = `${process.pid}_${Date.now()}`;
  const aliceName = `phase4_alice_${suffix}`;
  const bobName = `phase4_bob_${suffix}`;
  const password = 'phase4-test-password';
  const clients = [];
  const createClient = async (name) => {
    const client = new JsonLineClient(name);
    clients.push(client);
    await client.connect();
    return client;
  };

  try {
    const alice = await createClient('alice');
    const bob = await createClient('bob');
    await registerAndLogin(alice, aliceName, password);
    await registerAndLogin(bob, bobName, password);

    const incoming = bob.waitFor((m) => m.type === 'friend_request_received');
    alice.send({ type: 'send_friend_request', target: bobName });
    assert.equal(
      (await alice.waitFor((m) => m.type === 'friend_request_result')).action,
      'sent'
    );
    const request = await incoming;
    bob.send({ type: 'accept_friend_request', request_id: request.request_id });
    await Promise.all([
      alice.waitFor((m) => m.type === 'friend_request_result' && m.action === 'accepted'),
      bob.waitFor((m) => m.type === 'friend_request_result' && m.action === 'accepted'),
      alice.waitFor((m) => m.type === 'friends' && m.friends.length === 1),
      bob.waitFor((m) => m.type === 'friends' && m.friends.length === 1)
    ]);

    const bobRemoved = bob.waitFor(
      (m) => m.type === 'friend_request_result' && m.action === 'removed'
    );
    alice.send({ type: 'block_user', target: bobName });
    const blocked = await alice.waitFor((m) => m.type === 'block_result');
    assert.equal(blocked.success, 'true');
    assert.equal(blocked.action, 'blocked');
    assert.equal(blocked.target, bobName);
    assert.equal((await bobRemoved).peer, aliceName);

    alice.send({ type: 'blocked_users' });
    const blockedUsers = await alice.waitFor((m) => m.type === 'blocked_users');
    assert.deepEqual(blockedUsers.users.map((user) => user.username), [bobName]);

    alice.send({ type: 'friends' });
    bob.send({ type: 'friends' });
    assert.deepEqual((await alice.waitFor((m) => m.type === 'friends')).friends, []);
    assert.deepEqual((await bob.waitFor((m) => m.type === 'friends')).friends, []);

    await expectError(
      bob,
      { type: 'private', target: aliceName, message: 'blocked text',
        client_message_id: `blocked-bob-${suffix}` },
      /accepted friends/
    );
    await expectError(
      alice,
      { type: 'private', target: bobName, message: 'blocker text',
        client_message_id: `blocked-alice-${suffix}` },
      /accepted friends/
    );
    await expectError(
      bob,
      { type: 'file_message', target: aliceName, file_id: 'missing',
        client_message_id: `blocked-file-${suffix}` },
      /accepted friends/
    );
    await expectError(
      bob,
      { type: 'history_private', peer: aliceName, limit: '10' },
      /accepted friends/
    );
    await expectError(
      bob,
      { type: 'send_friend_request', target: aliceName },
      /not allowed/
    );

    bob.send({
      type: 'call_invite',
      to: aliceName,
      call_id: `phase4-${suffix}`,
      media: 'video'
    });
    assert.equal(
      (await bob.waitFor((m) => m.type === 'call_error')).reason,
      'friendship_required'
    );

    bob.send({ type: 'users' });
    assert.equal((await bob.waitFor((m) => m.type === 'users')).users, '');
    bob.send({ type: 'search_user', query: aliceName });
    const search = await bob.waitFor((m) => m.type === 'search_user_result');
    assert.equal(search.users[0].username, aliceName);
    assert.equal(search.users[0].online, false);

    alice.send({ type: 'unblock_user', target: bobName });
    const unblocked = await alice.waitFor((m) => m.type === 'block_result');
    assert.equal(unblocked.success, 'true');
    assert.equal(unblocked.action, 'unblocked');
    alice.send({ type: 'friends' });
    assert.deepEqual((await alice.waitFor((m) => m.type === 'friends')).friends, []);

    const newIncoming = alice.waitFor((m) => m.type === 'friend_request_received');
    bob.send({ type: 'send_friend_request', target: aliceName });
    assert.equal(
      (await bob.waitFor((m) => m.type === 'friend_request_result')).action,
      'sent'
    );
    assert.equal((await newIncoming).from_username, bobName);

    console.log('phase 4 blocking e2e passed');
  } finally {
    for (const client of clients) {
      client.close();
    }
  }
}

main().catch((error) => {
  console.error(error.stack || error.message);
  process.exitCode = 1;
});
