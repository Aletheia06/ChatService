'use strict';

const assert = require('node:assert/strict');
const fs = require('node:fs');
const net = require('node:net');
const path = require('node:path');
const { spawn } = require('node:child_process');

const host = '127.0.0.1';
const port = 8888;
const serverBinary = process.env.CHAT_SERVER_BIN ||
  path.resolve('build-wsl/chat_server_phase7');
const runId = `${process.pid}-${Date.now()}`;
const databasePath = path.resolve(`build-wsl/phase7-room-${runId}.sqlite3`);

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

async function waitForServer() {
  for (let attempt = 0; attempt < 50; ++attempt) {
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

async function startServer() {
  const child = spawn(serverBinary, ['--db', databasePath], {
    stdio: 'ignore'
  });
  child.on('error', () => {});
  await waitForServer();
  return child;
}

async function stopServer(child) {
  const hasStopped = () => child.exitCode !== null || child.signalCode !== null;
  if (hasStopped()) return;
  child.kill('SIGTERM');
  await Promise.race([
    new Promise((resolve) => child.once('exit', resolve)),
    new Promise((resolve) => setTimeout(resolve, 2000))
  ]);
  if (!hasStopped()) {
    const exited = new Promise((resolve) => child.once('exit', resolve));
    child.kill('SIGKILL');
    await exited;
  }
}

async function registerAndLogin(client, username) {
  client.send({
    type: 'register',
    username,
    display_name: username,
    password: `${username}-password`
  });
  assert.equal((await client.waitFor(
    (message) => message.type === 'register_result'
  )).success, 'true');
  client.send({ type: 'login', username, password: `${username}-password` });
  const login = await client.waitFor((message) => message.type === 'login_result');
  assert.equal(login.success, 'true');
  return login.token;
}

async function authenticate(client, token) {
  client.send({ type: 'authenticate', token });
  const login = await client.waitFor((message) => message.type === 'login_result');
  assert.equal(login.success, 'true');
}

async function main() {
  const room = `phase7-room-${runId}`;
  const aliceName = `p7alice${process.pid}`;
  const bobName = `p7bob${process.pid}`;
  const charlieName = `p7charlie${process.pid}`;
  let server = null;
  const clients = [];

  try {
    server = await startServer();
    const alice = new JsonLineClient('alice before restart');
    const bob = new JsonLineClient('bob before restart');
    const charlie = new JsonLineClient('charlie before restart');
    clients.push(alice, bob, charlie);
    await Promise.all([alice.connect(), bob.connect(), charlie.connect()]);
    const [aliceToken, bobToken, charlieToken] = await Promise.all([
      registerAndLogin(alice, aliceName),
      registerAndLogin(bob, bobName),
      registerAndLogin(charlie, charlieName)
    ]);

    alice.send({ type: 'create_room', room });
    assert.equal((await alice.waitFor(
      (message) => message.type === 'ok' && message.message === 'room created'
    )).message, 'room created');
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
      message: 'before restart',
      client_message_id: 'phase7-before-restart'
    });
    const [, , firstAck] = await Promise.all([
      alice.waitFor((message) => message.type === 'room' &&
        message.client_message_id === 'phase7-before-restart'),
      bob.waitFor((message) => message.type === 'room' &&
        message.client_message_id === 'phase7-before-restart'),
      alice.waitFor((message) => message.type === 'ok' &&
        message.client_message_id === 'phase7-before-restart')
    ]);

    for (const client of clients.splice(0)) client.close();
    await stopServer(server);
    server = await startServer();

    const restoredAlice = new JsonLineClient('alice after restart');
    const restoredBob = new JsonLineClient('bob after restart');
    const restoredCharlie = new JsonLineClient('charlie after restart');
    clients.push(restoredAlice, restoredBob, restoredCharlie);
    await Promise.all([
      restoredAlice.connect(),
      restoredBob.connect(),
      restoredCharlie.connect()
    ]);
    await Promise.all([
      authenticate(restoredAlice, aliceToken),
      authenticate(restoredBob, bobToken),
      authenticate(restoredCharlie, charlieToken)
    ]);

    restoredBob.send({
      type: 'room_msg',
      room,
      message: 'after restart',
      client_message_id: 'phase7-after-restart'
    });
    const [, , secondAck] = await Promise.all([
      restoredAlice.waitFor((message) => message.type === 'room' &&
        message.client_message_id === 'phase7-after-restart'),
      restoredBob.waitFor((message) => message.type === 'room' &&
        message.client_message_id === 'phase7-after-restart'),
      restoredBob.waitFor((message) => message.type === 'ok' &&
        message.client_message_id === 'phase7-after-restart')
    ]);

    restoredBob.send({ type: 'history_room', room, limit: '50' });
    const history = await restoredBob.waitFor(
      (message) => message.type === 'history_room_result'
    );
    assert.deepEqual(history.messages.map((message) => message.content),
                     ['before restart', 'after restart']);

    restoredCharlie.send({ type: 'history_room', room, limit: '50' });
    assert.match((await restoredCharlie.waitFor(
      (message) => message.type === 'error'
    )).message, /not in room/);
    restoredCharlie.send({
      type: 'room_msg',
      room,
      message: 'unauthorized',
      client_message_id: 'phase7-charlie-denied'
    });
    assert.equal((await restoredCharlie.waitFor(
      (message) => message.type === 'error' &&
        message.client_message_id === 'phase7-charlie-denied'
    )).action, 'message_rejected');
    restoredCharlie.send({
      type: 'message_delivered',
      message_id: firstAck.id
    });
    assert.match((await restoredCharlie.waitFor(
      (message) => message.type === 'error'
    )).message, /receipt not allowed/);
    restoredCharlie.send({ type: 'recall_message', message_id: firstAck.id });
    assert.match((await restoredCharlie.waitFor(
      (message) => message.type === 'error'
    )).message, /recall not allowed/);

    restoredAlice.send({ type: 'leave', room });
    await restoredAlice.waitFor((message) => message.type === 'ok' &&
      message.message === 'left room');
    restoredAlice.send({ type: 'history_room', room, limit: '50' });
    assert.match((await restoredAlice.waitFor(
      (message) => message.type === 'error'
    )).message, /not in room/);
    restoredAlice.send({
      type: 'message_delivered',
      message_id: secondAck.id
    });
    assert.match((await restoredAlice.waitFor(
      (message) => message.type === 'error'
    )).message, /receipt not allowed/);
    restoredAlice.send({ type: 'recall_message', message_id: firstAck.id });
    assert.match((await restoredAlice.waitFor(
      (message) => message.type === 'error'
    )).message, /recall not allowed/);

    restoredBob.send({
      type: 'room_msg',
      room,
      message: 'equal member after creator left',
      client_message_id: 'phase7-equal-member'
    });
    await Promise.all([
      restoredBob.waitFor((message) => message.type === 'room' &&
        message.client_message_id === 'phase7-equal-member'),
      restoredBob.waitFor((message) => message.type === 'ok' &&
        message.client_message_id === 'phase7-equal-member')
    ]);
    await new Promise((resolve) => setTimeout(resolve, 200));
    assert.equal(restoredAlice.messages.some((message) =>
      message.type === 'room' &&
      message.client_message_id === 'phase7-equal-member'), false);

    console.log('phase 7 room persistence e2e passed');
  } finally {
    for (const client of clients) client.close();
    if (server) await stopServer(server);
    for (const suffix of ['', '-wal', '-shm']) {
      fs.rmSync(`${databasePath}${suffix}`, { force: true });
    }
  }
}

main().catch((error) => {
  console.error(error.stack || error.message);
  process.exitCode = 1;
});
