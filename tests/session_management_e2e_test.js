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

async function login(client, username, password) {
  client.send({ type: 'login', username, password });
  return client.waitFor((message) => message.type === 'login_result');
}

async function main() {
  const suffix = `${process.pid}_${Date.now()}`;
  const username = `phase3_${suffix}`;
  const oldPassword = 'phase3-old-password';
  const newPassword = 'phase3-new-password';
  const clients = [];
  const createClient = async (name) => {
    const client = new JsonLineClient(name);
    clients.push(client);
    await client.connect();
    return client;
  };

  try {
    const current = await createClient('current');
    current.send({
      type: 'register',
      username,
      display_name: 'Phase 3 User',
      password: oldPassword
    });
    assert.equal((await current.waitFor((m) => m.type === 'register_result')).success, 'true');
    const currentLogin = await login(current, username, oldPassword);
    assert.equal(currentLogin.success, 'true');

    const other = await createClient('other');
    const otherLogin = await login(other, username, oldPassword);
    assert.equal(otherLogin.success, 'true');

    current.send({ type: 'list_sessions' });
    const listed = await current.waitFor((m) => m.type === 'sessions');
    assert.equal(listed.sessions.length, 2);
    const currentInfo = listed.sessions.find((session) => session.current === true);
    const otherInfo = listed.sessions.find((session) => session.current === false);
    assert.match(currentInfo.session_id, /^[0-9a-f]{64}$/);
    assert.match(otherInfo.session_id, /^[0-9a-f]{64}$/);
    assert.ok(Number(currentInfo.created_at) > 0);
    assert.ok(Number(currentInfo.last_seen_at) > 0);

    const revokedNotice = other.waitFor((m) => m.type === 'session_revoked');
    current.send({ type: 'revoke_session', session_id: otherInfo.session_id });
    const revokedResult = await current.waitFor((m) => m.type === 'revoke_session_result');
    assert.equal(revokedResult.success, 'true');
    assert.equal((await revokedNotice).session_id, otherInfo.session_id);

    const rejectedToken = await createClient('rejected-token');
    rejectedToken.send({ type: 'authenticate', token: otherLogin.token });
    assert.match(
      (await rejectedToken.waitFor((m) => m.type === 'error')).message,
      /invalid or expired/
    );

    const passwordPeer = await createClient('password-peer');
    assert.equal((await login(passwordPeer, username, oldPassword)).success, 'true');
    current.send({
      type: 'change_password',
      old_password: 'wrong-password',
      new_password: newPassword
    });
    assert.equal(
      (await current.waitFor((m) => m.type === 'change_password_result')).success,
      'false'
    );
    passwordPeer.send({ type: 'list_sessions' });
    assert.ok((await passwordPeer.waitFor((m) => m.type === 'sessions')).sessions.length >= 2);

    const passwordRevoked = passwordPeer.waitFor((m) => m.type === 'session_revoked');
    current.send({
      type: 'change_password',
      old_password: oldPassword,
      new_password: newPassword
    });
    assert.equal(
      (await current.waitFor((m) => m.type === 'change_password_result')).success,
      'true'
    );
    assert.equal((await passwordRevoked).reason, 'password_changed');

    current.send({ type: 'list_sessions' });
    const afterPasswordChange = await current.waitFor((m) => m.type === 'sessions');
    assert.equal(afterPasswordChange.sessions.length, 1);
    assert.equal(afterPasswordChange.sessions[0].current, true);

    const oldLoginClient = await createClient('old-password');
    assert.equal((await login(oldLoginClient, username, oldPassword)).success, 'false');
    const otherAfterChange = await createClient('other-after-change');
    assert.equal((await login(otherAfterChange, username, newPassword)).success, 'true');

    const otherRevoked = otherAfterChange.waitFor((m) => m.type === 'session_revoked');
    current.send({ type: 'revoke_other_sessions' });
    assert.equal(
      (await current.waitFor((m) => m.type === 'revoke_other_sessions_result')).success,
      'true'
    );
    assert.equal((await otherRevoked).reason, 'revoked_other_sessions');

    const selfRevoked = await createClient('self-revoked');
    const selfLogin = await login(selfRevoked, username, newPassword);
    assert.equal(selfLogin.success, 'true');
    selfRevoked.send({ type: 'list_sessions' });
    const selfSessions = await selfRevoked.waitFor((m) => m.type === 'sessions');
    const selfSession = selfSessions.sessions.find((session) => session.current === true);
    const selfNotice = selfRevoked.waitFor((m) => m.type === 'session_revoked');
    selfRevoked.send({ type: 'revoke_session', session_id: selfSession.session_id });
    assert.equal(
      (await selfRevoked.waitFor((m) => m.type === 'revoke_session_result')).success,
      'true'
    );
    assert.equal((await selfNotice).session_id, selfSession.session_id);

    const selfTokenRejected = await createClient('self-token-rejected');
    selfTokenRejected.send({ type: 'authenticate', token: selfLogin.token });
    assert.match(
      (await selfTokenRejected.waitFor((m) => m.type === 'error')).message,
      /invalid or expired/
    );

    console.log('phase 3 session management e2e passed');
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
