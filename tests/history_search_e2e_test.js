'use strict';

const assert = require('node:assert/strict');
const fs = require('node:fs');
const net = require('node:net');
const path = require('node:path');
const { spawn } = require('node:child_process');

const host = '127.0.0.1';
const port = Number(process.env.CHAT_TEST_PORT || '8888');
const serverBinary = process.env.CHAT_SERVER_BIN ||
  path.resolve('build-wsl/chat_server_phase9');
const runId = `${process.pid}-${Date.now()}`;
const databasePath = path.resolve(`build-wsl/phase9-search-${runId}.sqlite3`);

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

async function assertPortAvailable() {
  await new Promise((resolve, reject) => {
    const probe = net.createConnection({ host, port });
    let settled = false;
    const finish = (error) => {
      if (settled) return;
      settled = true;
      probe.destroy();
      if (error) reject(error);
      else resolve();
    };
    probe.setTimeout(500, () => finish());
    probe.once('connect', () => finish(
      new Error(`port ${port} is already in use`)
    ));
    probe.once('error', (error) => {
      if (error.code === 'ECONNREFUSED') finish();
      else finish(error);
    });
  });
}

async function waitForServer(server, getSpawnError) {
  for (let attempt = 0; attempt < 50; ++attempt) {
    const spawnError = getSpawnError();
    if (spawnError) throw spawnError;
    if (server.exitCode !== null || server.signalCode !== null) {
      throw new Error('chat server exited before accepting connections');
    }
    const probe = new JsonLineClient('server probe');
    try {
      await probe.connect();
      probe.close();
      return;
    } catch (_) {
      probe.close();
      await new Promise((resolve) => setTimeout(resolve, 100));
    }
  }
  throw new Error('server did not start');
}

async function registerAndLogin(client, username) {
  const password = `${username}-password`;
  client.send({
    type: 'register',
    username,
    display_name: username,
    password
  });
  assert.equal((await client.waitFor(
    (message) => message.type === 'register_result'
  )).success, 'true');
  client.send({ type: 'login', username, password });
  assert.equal((await client.waitFor(
    (message) => message.type === 'login_result'
  )).success, 'true');
}

async function sendPrivate(sender, receiver, content, clientMessageId) {
  sender.send({
    type: 'private',
    target: receiver.name,
    message: content,
    client_message_id: clientMessageId
  });
  const [, ack] = await Promise.all([
    receiver.waitFor((message) => message.type === 'private' &&
      message.client_message_id === clientMessageId),
    sender.waitFor((message) => message.type === 'ok' &&
      message.client_message_id === clientMessageId)
  ]);
  return ack;
}

async function main() {
  const usernames = {
    alice: `p9alice${process.pid}`,
    bob: `p9bob${process.pid}`,
    charlie: `p9charlie${process.pid}`
  };
  const room = `p9-room-${runId}`;
  const clients = [];
  let server = null;

  try {
    await assertPortAvailable();
    let serverSpawnError = null;
    server = spawn(serverBinary, ['--db', databasePath], { stdio: 'ignore' });
    server.once('error', (error) => {
      serverSpawnError = error;
    });
    await waitForServer(server, () => serverSpawnError);
    await new Promise((resolve) => setImmediate(resolve));
    if (serverSpawnError) throw serverSpawnError;
    if (server.exitCode !== null || server.signalCode !== null) {
      throw new Error('chat server exited immediately after startup');
    }

    const alice = new JsonLineClient(usernames.alice);
    const bob = new JsonLineClient(usernames.bob);
    const charlie = new JsonLineClient(usernames.charlie);
    clients.push(alice, bob, charlie);
    await Promise.all([alice.connect(), bob.connect(), charlie.connect()]);
    await Promise.all([
      registerAndLogin(alice, usernames.alice),
      registerAndLogin(bob, usernames.bob),
      registerAndLogin(charlie, usernames.charlie)
    ]);

    const incoming = bob.waitFor(
      (message) => message.type === 'friend_request_received'
    );
    alice.send({ type: 'send_friend_request', target: usernames.bob });
    await alice.waitFor((message) => message.type === 'friend_request_result' &&
      message.action === 'sent');
    const request = await incoming;
    bob.send({ type: 'accept_friend_request', request_id: request.request_id });
    await Promise.all([
      alice.waitFor((message) => message.type === 'friend_request_result' &&
        message.action === 'accepted'),
      bob.waitFor((message) => message.type === 'friend_request_result' &&
        message.action === 'accepted')
    ]);

    charlie.send({
      type: 'search_history',
      conversation_type: 'private',
      conversation_id: usernames.alice,
      query: 'needle'
    });
    assert.match((await charlie.waitFor(
      (message) => message.type === 'error'
    )).message, /accepted friends/);

    const oldest = await sendPrivate(alice,
                                     bob,
                                     'needle oldest',
                                     'phase9-private-1');
    await sendPrivate(bob, alice, 'not a match', 'phase9-private-2');
    const newest = await sendPrivate(alice,
                                     bob,
                                     'NEEDLE newest',
                                     'phase9-private-3');

    bob.send({
      type: 'search_history',
      conversation_type: 'private',
      conversation_id: usernames.alice,
      query: 'needle',
      limit: '1'
    });
    const firstPage = await bob.waitFor(
      (message) => message.type === 'search_history_result'
    );
    assert.equal(firstPage.conversation_type, 'private');
    assert.equal(firstPage.conversation_id, usernames.alice);
    assert.deepEqual(firstPage.messages.map((message) => String(message.id)),
                     [String(newest.id)]);
    assert.equal(firstPage.has_more, true);
    assert.equal(String(firstPage.next_before_message_id), String(newest.id));

    bob.send({
      type: 'search_history',
      conversation_type: 'private',
      conversation_id: usernames.alice,
      query: 'needle',
      limit: '1',
      before_message_id: firstPage.next_before_message_id
    });
    const secondPage = await bob.waitFor(
      (message) => message.type === 'search_history_result'
    );
    assert.deepEqual(secondPage.messages.map((message) => String(message.id)),
                     [String(oldest.id)]);
    assert.equal(secondPage.has_more, false);

    alice.send({ type: 'recall_message', message_id: newest.id });
    await Promise.all([
      alice.waitFor((message) => message.type === 'message_recalled' &&
        String(message.message_id) === String(newest.id)),
      bob.waitFor((message) => message.type === 'message_recalled' &&
        String(message.message_id) === String(newest.id))
    ]);
    bob.send({
      type: 'search_history',
      conversation_type: 'private',
      conversation_id: usernames.alice,
      query: 'needle'
    });
    assert.deepEqual((await bob.waitFor(
      (message) => message.type === 'search_history_result'
    )).messages.map((message) => String(message.id)), [String(oldest.id)]);

    bob.send({ type: 'remove_friend', target: usernames.alice });
    await bob.waitFor((message) => message.type === 'friend_request_result' &&
      message.action === 'removed');
    bob.send({
      type: 'search_history',
      conversation_type: 'private',
      conversation_id: usernames.alice,
      query: 'needle'
    });
    assert.match((await bob.waitFor(
      (message) => message.type === 'error'
    )).message, /accepted friends/);

    alice.send({ type: 'create_room', room });
    await alice.waitFor((message) => message.type === 'ok' &&
      message.message === 'room created');
    alice.send({ type: 'join', room });
    bob.send({ type: 'join', room });
    await Promise.all([
      alice.waitFor((message) => message.type === 'ok' &&
        message.message === 'joined room'),
      bob.waitFor((message) => message.type === 'ok' &&
        message.message === 'joined room')
    ]);
    alice.send({
      type: 'room_msg',
      room,
      message: 'room needle',
      client_message_id: 'phase9-room-1'
    });
    await Promise.all([
      alice.waitFor((message) => message.type === 'room' &&
        message.client_message_id === 'phase9-room-1'),
      bob.waitFor((message) => message.type === 'room' &&
        message.client_message_id === 'phase9-room-1'),
      alice.waitFor((message) => message.type === 'ok' &&
        message.client_message_id === 'phase9-room-1')
    ]);

    charlie.send({
      type: 'search_history',
      conversation_type: 'room',
      conversation_id: room,
      query: 'needle'
    });
    assert.match((await charlie.waitFor(
      (message) => message.type === 'error'
    )).message, /not in room/);

    bob.send({
      type: 'search_history',
      conversation_type: 'room',
      conversation_id: room,
      query: 'needle'
    });
    const roomResult = await bob.waitFor(
      (message) => message.type === 'search_history_result'
    );
    assert.equal(roomResult.messages.length, 1);
    assert.equal(roomResult.messages[0].room, room);
    assert.equal(roomResult.messages[0].content, 'room needle');

    bob.send({ type: 'leave', room });
    await bob.waitFor((message) => message.type === 'ok' &&
      message.message === 'left room');
    bob.send({
      type: 'search_history',
      conversation_type: 'room',
      conversation_id: room,
      query: 'needle'
    });
    assert.match((await bob.waitFor(
      (message) => message.type === 'error'
    )).message, /not in room/);

    alice.send({
      type: 'search_history',
      conversation_type: 'room',
      conversation_id: room,
      query: '   '
    });
    assert.match((await alice.waitFor(
      (message) => message.type === 'error'
    )).message, /query/);

    console.log('phase 9 history search e2e passed');
  } finally {
    for (const client of clients) client.close();
    if (server && server.exitCode === null && server.signalCode === null) {
      server.kill('SIGTERM');
      await Promise.race([
        new Promise((resolve) => server.once('exit', resolve)),
        new Promise((resolve) => setTimeout(resolve, 2000))
      ]);
      if (server.exitCode === null && server.signalCode === null) {
        server.kill('SIGKILL');
      }
    }
    for (const suffix of ['', '-wal', '-shm']) {
      fs.rmSync(`${databasePath}${suffix}`, { force: true });
    }
  }
}

main().catch((error) => {
  console.error(error.stack || error.message);
  process.exitCode = 1;
});
