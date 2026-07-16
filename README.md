# ChatService

**Language:** [English](README.md) | [中文](README.zh-CN.md)

ChatService is a muduo-based TCP chat platform with password accounts,
persistent friends, friend-scoped presence, SQLite history, HTTP file uploads,
Qt and browser clients, and one-to-one WebRTC signaling.

The server and client speak a simple line-delimited JSON protocol: each TCP message is one JSON object followed by `\n`.

## Local/Test Upgrade Status

This upgrade is prepared and verified locally; it has **not** been deployed to
the production domain.

- Passwords use PBKDF2-HMAC-SHA256 through OpenSSL with a random 16-byte salt
  and 210,000 iterations.
- Session tokens are random 256-bit values; only SHA-256 digests are persisted.
- Migration 001 adds `users`, `sessions`, `friendships`, `friend_requests`,
  `rooms`, `room_members`, `files`, and migration metadata. Existing
  `messages` records are preserved.
- Private chat, private history, files, and video calls require an accepted
  friendship. Presence updates go only to friends.
- Files use HTTP `POST /api/upload`; WebSocket/TCP carries metadata only.
- Existing WebRTC media behavior remains unchanged.
- Qt supports registration/password login and existing text chat. Friend
  management and file sending are web-first in this pass.

The canonical message list is in [docs/PROTOCOL.md](docs/PROTOCOL.md).

### Mandatory Database Backup

Before starting a migrated server against any existing database:

```powershell
.\tools\backup_database.ps1 -Database .\chat_history.sqlite3
```

The script uses SQLite's online backup API, copies available WAL/SHM sidecars,
runs `PRAGMA integrity_check`, and prints SHA-256 hashes. The `.backup` output
is the canonical restore input; the raw database and sidecars are diagnostic
evidence, not a guaranteed point-in-time restore set. Backups are written
under the ignored `backups/` directory and include `manifest.json` plus a
detached `manifest.sha256`. That checksum detects accidental mismatch but is
not a cryptographic signature. `-OutputRoot` accepts either a relative or
absolute path. Retain the canonical backup outside Git for rollback.

### Local Build And Test

```sh
sudo apt install cmake build-essential libboost-dev libsqlite3-dev libssl-dev
cmake -S . -B build -DCHATSERVICE_BUILD_TESTS=ON
cmake --build build -j
ctest --test-dir build --output-on-failure

cd ws-gateway
npm install
npm run check
npm test
```

The same bounded build/test surface runs on every push and pull request through
`.github/workflows/ci.yml`: C++ plus CTest, the Qt client build, and gateway
checks/tests. CI never deploys, opens SSH connections, or runs pressure tests.
Runtime variables and fail-closed rules are summarized in
[docs/CONFIGURATION.md](docs/CONFIGURATION.md).

With an isolated server and gateway already running, exercise the mandatory
HTTP path explicitly rather than relying on the optional TCP-only fallback:

```sh
CHAT_TEST_UPLOAD_BASE=http://127.0.0.1:9000 \
  node tests/e2e_http_upload_test.js
```

Start the C++ server and gateway with the same non-committed internal upload
credential (32 characters minimum). For example, in one test shell:

```sh
export CHATSERVICE_INTERNAL_SECRET="$(openssl rand -hex 32)"
./build/bin/chat_server --db /tmp/chatservice-local.sqlite3 &
cd ws-gateway
npm start
```

Without this value, chat still works but `POST /api/upload` fails closed with
HTTP 503. The credential is only for the loopback gateway-to-server trust
boundary; users still authenticate uploads with a Bearer session token.

Serve `web-client/` from a local HTTP server or Nginx. If it uses a different
port from the gateway, set Advanced Settings to `ws://127.0.0.1:9000/ws`.

### Manual Test Checklist

1. Back up the database and verify `integrity_check = ok`.
2. Register Alice and Bob; confirm duplicate usernames are rejected.
3. Confirm wrong-password login is rejected.
4. Complete friend request/accept and restart persistence checks.
5. Verify friend-only offline/online presence after disconnect/reconnect.
6. Send private text and reload history.
7. Upload an image and a normal file; verify preview/download.
8. Reject oversized and disallowed-MIME uploads.
9. Test video invite/accept/reject/end and WebRTC signaling.
10. Build Qt and test registration, login, text, rooms, and history.
11. Test `/` and `/ws` through staging Nginx. Run the mandatory HTTP upload
    E2E directly against the loopback gateway on port 9000.
12. Confirm a direct `register_file` request without the internal gateway
    credential is rejected.

`GET /uploads/...` is still unauthenticated inside the gateway. The checked-in
Nginx template intentionally does not expose upload/download routes in this
phase; keep port 9000 private and do not deploy sensitive files until the
planned authorized download flow is complete.

## Architecture

- `server/ChatServer.*` integrates muduo `EventLoop` and `TcpServer`, configures the worker event-loop pool, owns connection lifecycle, and routes requests.
- `server/ChatSession.*` stores per-connection state, including the logged-in username and current raw session token.
- `server/ChatStorage.*` owns SQLite persistence, authoritative room membership, history queries, and JSON history export.
- `server/CallManager.*` owns the mutex-protected one-to-one call state machine.
- `server/services/AuthService.*` owns registration, login, token restore, and logout.
- `server/services/FriendService.*` owns friend search/request/accept/remove operations.
- `server/security/PasswordHasher.*` owns password hashing and token generation.
- `server/UserManager.*` maintains the thread-safe online user map and supports one-lock connection snapshots for broadcasts.
- `server/ServerMetrics.*` records online users, message rate, average latency, total connections, and dropped connections.
- `client/` contains the muduo `TcpClient` wrapper and an interactive command-line client.
- `qt-client/` contains the Qt 6 Widgets GUI client.
- `common/Json.*` implements the small JSON object parser and serializer used by the wire protocol.
- `common/Protocol.*` translates CLI commands into JSON requests and attaches client send timestamps for latency measurement.
- `tests/` contains focused CTest checks for configuration and protocol behavior.
- `ws-gateway/` contains a Node.js WebSocket-to-TCP gateway for browser clients.
- `web-client/` contains a plain HTML/CSS/JavaScript browser client.
- `web-client/webrtc.js` owns browser media capture and `RTCPeerConnection` behavior.

The repository server binds to `chatservice::kServerHost:chatservice::kServerPort` from `common/Config.h`, currently loopback `127.0.0.1:8888`. Keep that plaintext listener private. Native remote clients connect through the TLS entry in `tools/tls-proxy.js`; the checked-in proxy defaults to a local test listener and no cloud target is currently authorized.

## Directory Structure

```text
ChatService/
|-- CMakeLists.txt
|-- README.md
|-- client/
|   |-- ChatClient.cc
|   |-- ChatClient.h
|   `-- main.cc
|-- common/
|   |-- Config.h
|   |-- Json.cc
|   |-- Json.h
|   |-- Protocol.cc
|   `-- Protocol.h
|-- server/
|   |-- ChatServer.cc
|   |-- ChatServer.h
|   |-- ChatSession.cc
|   |-- ChatSession.h
|   |-- ChatStorage.cc
|   |-- ChatStorage.h
|   |-- ServerMetrics.cc
|   |-- ServerMetrics.h
|   |-- UserManager.cc
|   |-- UserManager.h
|   `-- main.cc
|-- tests/
|   |-- CMakeLists.txt
|   |-- config_test.cc
|   `-- protocol_test.cc
|-- tools/
|   `-- StressClient.cc
|-- qt-client/
|-- web-client/
|   |-- app.js
|   |-- index.html
|   `-- style.css
|-- ws-gateway/
|   |-- config.js
|   |-- package.json
|   `-- server.js
`-- muduo/
```

## JSON Protocol

Requests and responses are line-delimited JSON objects. Existing request fields remain string-compatible; the server also accepts numeric scalar fields for history limits and timestamps.

Login:

```json
{"type":"login","username":"alice","password":"correct horse battery staple"}
```

Registration:

```json
{"type":"register","username":"alice","display_name":"Alice","password":"correct horse battery staple"}
```

Logout:

```json
{"type":"logout"}
```

List online users:

```json
{"type":"users"}
```

Private message:

```json
{"type":"private","target":"alice","message":"hello"}
```

Private messages are stored even if the receiver is offline. If the receiver is online, the server also delivers a live event.

Create and use rooms:

```json
{"type":"create_room","room":"lobby"}
{"type":"join","room":"lobby"}
{"type":"leave","room":"lobby"}
{"type":"room_msg","room":"lobby","message":"hello everyone"}
```

Load private or room history:

```json
{"type":"history_private","peer":"alice","limit":50}
{"type":"history_room","room":"lobby","limit":50}
```

The command-line client adds a `sent_at_us` field to generated JSON requests. The server uses it for end-to-end latency. Raw JSON clients may also include that field.

Server responses use JSON too:

```json
{"type":"login_result","success":"true","message":"login succeeded","username":"alice","display_name":"Alice","token":"<64 hex characters>","expires_at":"1712592000","duplicate_policy":"allow_multiple_devices"}
{"type":"ok","message":"private message saved","target":"bob","id":"12","created_at":"1710000000"}
{"type":"private","from":"bob","message":"hello","id":"13","created_at":"1710000001"}
{"type":"room","room":"lobby","from":"alice","message":"hello everyone","id":"14","created_at":"1710000002"}
{"type":"history_private_result","peer":"alice","messages":[{"id":1,"sender":"alice","receiver":"bob","content":"hello","created_at":1710000000}]}
{"type":"history_room_result","room":"lobby","messages":[{"id":2,"sender":"alice","room":"lobby","content":"hello everyone","created_at":1710000000}]}
```

## Client Commands

The command-line client accepts command text and converts it to JSON:

```text
REGISTER alice password123 Alice
LOGIN alice password123
LOGOUT
USERS
PRIVATE target_username message
CREATE_ROOM room_name
JOIN room_name
LEAVE room_name
ROOM_MSG room_name message
HISTORY_PRIVATE peer [limit]
HISTORY_ROOM room [limit]
```

You can also paste a raw JSON request that follows the protocol.

## WebSocket Gateway And Web Client

The browser client is an external layer around the existing C++ server. It does not change the TCP JSON-line protocol:

```text
Browser Web Client
  -> WebSocket
Node.js WebSocket Gateway
  -> TCP JSON line, one JSON object followed by \n
Existing C++/muduo chat_server
```

The gateway creates one TCP connection to the C++ server for each browser WebSocket connection. Browser messages are parsed as JSON objects, serialized back to compact JSON, and sent to the TCP server with a trailing newline. TCP responses are buffered and split by newline before each complete JSON object is forwarded to the browser, so sticky packets and partial packets are handled at the gateway boundary.

By default the gateway listens on `127.0.0.1:9000` and connects to the chat server at `127.0.0.1:8888`. Override these values with environment variables:

```sh
CHATSERVICE_INTERNAL_SECRET='<same 32+ character value used by chat_server>' \
WS_ALLOWED_ORIGINS='http://127.0.0.1:8080' \
WS_HOST=127.0.0.1 WS_PORT=9000 \
CHAT_TCP_HOST=127.0.0.1 CHAT_TCP_PORT=8888 npm start
```

`WS_ALLOWED_ORIGINS` is mandatory for browser connections. It is a
comma-separated list of exact HTTP(S) origins; missing origins, wildcards, and
lookalike prefixes or suffixes are rejected during the upgrade handshake.

The web client reuses the existing request and response names: `login`, `logout`, `users`, `private`, `create_room`, `join`, `leave`, `room_msg`, `history_private`, and `history_room`. The server has no room-list API, so the browser keeps joined rooms locally, just like the Qt client.

When `web-client/` is served over HTTP or HTTPS, the browser login page derives its WebSocket URL from the current page host:

```text
http://chat.example.com  ->  ws://chat.example.com/ws
https://chat.example.com ->  wss://chat.example.com/ws
```

This keeps the static frontend deployment-friendly. Do not hardcode a public server IP into the browser files. If you open `web-client/index.html` directly from disk for local testing, the fallback Gateway value is `ws://localhost:9000`.

### One-to-One WebRTC Video Calls

The web client supports one-to-one video calls. Audio and video do not pass
through the C++ server or Node.js gateway:

```text
Browser A <-- WebRTC audio/video --> Browser B
    |                                  |
    +-- WebSocket/TCP signaling -------+
```

The C++ server forwards only call control, SDP, and ICE messages:

```text
call_invite
call_accept
call_reject
call_busy
call_cancel
call_hangup
call_timeout
call_error
webrtc_offer
webrtc_answer
ice_candidate
```

Every signaling request includes `to` and `call_id`. The server ignores any
client-supplied `from` value and uses the authenticated session username.
Examples:

```json
{"type":"call_invite","to":"bob","call_id":"550e8400-e29b-41d4-a716-446655440000","media":"video"}
{"type":"call_accept","to":"alice","call_id":"550e8400-e29b-41d4-a716-446655440000"}
{"type":"webrtc_offer","to":"bob","call_id":"550e8400-e29b-41d4-a716-446655440000","sdp":{"type":"offer","sdp":"..."}}
{"type":"ice_candidate","to":"bob","call_id":"550e8400-e29b-41d4-a716-446655440000","candidate":{"candidate":"...","sdpMid":"0","sdpMLineIndex":0}}
```

`CallManager` gives each non-idle user one state:

- `calling`: caller is waiting for an answer.
- `ringing`: callee has an incoming invitation.
- `in_call`: the invitation was accepted and WebRTC signaling is allowed.
- `idle`: represented by no active entry.

Starting a call atomically reserves both users. This allows independent pairs,
such as Alice/Bob and Charlie/David, while preventing any user from joining two
calls. Accept/reject/cancel/hangup operations must match the current peer and
`call_id`. SDP and ICE forwarding is allowed only for two users in the same
accepted call. Logout, TCP/WebSocket disconnect, and browser refresh clear the
server state and notify the remaining peer.

The browser uses a 30-second ringing timer. After acceptance, the caller sends
the offer, the callee sends the answer, and both sides exchange ICE candidates.
The development ICE configuration is centralized in `web-client/webrtc.js`:

```js
const RTC_CONFIG = {
  iceServers: [
    { urls: 'stun:stun.l.google.com:19302' }
  ]
};
```

#### Local Browser Test

1. Build and start the C++ server:

   ```sh
   export CHATSERVICE_INTERNAL_SECRET="$(openssl rand -hex 32)"
   ./build/bin/chat_server
   ```

2. Start the WebSocket gateway:

   ```sh
   cd ws-gateway
   npm ci
   export CHATSERVICE_INTERNAL_SECRET='<same value used in step 1>'
   npm start
   ```

3. Serve the browser files instead of opening them directly:

   ```sh
   python3 -m http.server 8080 --directory web-client
   ```

4. Open `http://localhost:8080` in two tabs. In Advanced Settings set the
   gateway to `ws://localhost:9000`, then log in as `alice` and `bob`.
5. Click `Video Call` next to Bob, accept in Bob's tab, grant camera/microphone
   access, verify both videos, and hang up.

Also verify rejection, the 30-second timeout, denied media permission, a third
user receiving `User is busy`, and two independent pairs calling at the same
time. Use five tabs (`alice`, `bob`, `charlie`, `david`, `eve`) for the full
two-call scenario.

#### Production Requirements

Camera and microphone APIs require a secure context. `localhost` is normally
allowed for development, but public deployments must serve the page over
HTTPS. When the page uses HTTPS, signaling must use WSS; the existing frontend
selects `wss://<current-host>/ws`, and the provided Nginx configuration proxies
that path to the loopback gateway.

The public STUN server is suitable for development but does not guarantee
connectivity through restrictive or symmetric NAT. Add a TURN service to
`RTC_CONFIG.iceServers` before production, preferably with short-lived
credentials. This MVP has no SFU/MCU or media relay other than a future TURN
fallback, so it remains strictly one-to-one.

## High-Concurrency Design

The server calls `TcpServer::setThreadNum(kWorkerThreadCount)` with `kWorkerThreadCount = 4`. muduo accepts connections on the base loop and distributes established connections across worker `EventLoop` threads, so socket reads and writes do not all run on one loop.

The main shared state is intentionally narrow:

- User lookup is protected by one mutex inside `UserManager`.
- Room membership is persistent SQLite state protected by `ChatStorage`; room access-control transitions are serialized before taking member snapshots.
- Per-connection `ChatSession` lookup uses muduo connection context instead of a global session map on the message hot path.
- Broadcasts first take short snapshots, then release locks before sending.
- Room broadcast serializes the JSON event once and reuses the same string for every recipient.

Network sends happen after the persistent member snapshot has been loaded and storage locks are released, which avoids holding room state behind slow clients.

## Metrics And Benchmark Output

The server records:

- `online_users`
- `messages_per_second`
- `average_latency_us`
- `total_messages`
- `total_connections`
- `dropped_connections`

Every `kMetricsIntervalSeconds` seconds, the server prints and logs a benchmark line:

```text
stats online_users=2 messages_per_second=128.4 average_latency_us=731.2 total_messages=642 total_connections=10 dropped_connections=8
```

`messages_per_second` and `average_latency_us` are interval-based. `total_messages`, `total_connections`, and `dropped_connections` are cumulative. If a request has `sent_at_us`, latency is measured from client send time to server handling time. Otherwise, the server falls back to muduo receive time.

## Asynchronous Logging

`server/main.cc` installs muduo `AsyncLogging` through `muduo::Logger::setOutput`. Server logs are written by a background logging thread into files named like:

```text
chatservice.YYYYMMDD-HHMMSS.hostname.pid.log
```

This keeps request-handling event loops from doing synchronous log file writes on the hot path.

## Bottleneck Analysis

The Stage 1 server could bottleneck in four places:

- A single I/O loop would serialize all client socket activity.
- A global session map lookup on every message would add avoidable locking.
- Room broadcast could repeatedly lock user state for each member.
- Synchronous logging could turn disk I/O into request latency.

Stage 2 addresses those points with muduo worker loops, connection-context session lookup, one-lock recipient snapshots, reusable serialized broadcast payloads, atomic metrics counters, and asynchronous logging. The remaining likely bottlenecks are JSON parsing cost, large room fan-out, and slow client output buffers. Those are acceptable for this stage because the protocol is still intentionally simple and the broadcast path no longer holds shared-state locks while sending.

## Build From A Fresh GitHub Clone

The muduo server tree is Linux-oriented, so build the server, CLI client, and stress tool on Linux or WSL. From a fresh GitHub checkout:

```sh
git clone <your-repo-url> ChatService
cd ChatService
sudo apt update
sudo apt install cmake build-essential libboost-dev sqlite3 libsqlite3-dev
```

Configure and build the server-side project:

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build --output-on-failure
```

After this, the generated binaries are under `build/bin/`:

```text
build/bin/chat_server
build/bin/chat_client
build/bin/stress_client
```

Build the Qt GUI client separately with Qt 6. On Linux:

```sh
cmake -S qt-client -B build-qt-client -DCMAKE_BUILD_TYPE=Release
cmake --build build-qt-client
```

On Windows, install Qt 6 first, then pass your Qt install path if CMake cannot find it:

```bat
cmake -S qt-client -B build-qt-client -DCMAKE_PREFIX_PATH=C:\Qt\6.7.0\msvc2019_64
cmake --build build-qt-client --config Release
```

Install the WebSocket gateway dependencies with Node.js 18 or newer:

```sh
cd ws-gateway
npm install
cd ..
```

## SQLite Persistence

The server stores private and room messages in SQLite through `server/ChatStorage.*`. The default database path is `chat_history.sqlite3` relative to the server process working directory.

You can change the database path with either:

```sh
CHATSERVICE_DB_PATH=/var/lib/chatservice/chat_history.sqlite3 ./build/bin/chat_server
./build/bin/chat_server --db /var/lib/chatservice/chat_history.sqlite3
```

SQLite WAL mode and `synchronous=NORMAL` are enabled at startup. Private conversations use normalized ids in the form `private:min_user:max_user`, so `alice` to `bob` and `bob` to `alice` load the same history thread.

For a safe offline export, stop the server or point at a stable database copy, then run:

```sh
./build/bin/chat_server --db chat_history.sqlite3 --dump-history history_dump.json
```

## Stress Test

The C++ stress tool uses `std::thread` and POSIX sockets. By default it starts
1000 concurrent clients. Against a dedicated benchmark database, each client
registers/logs in with a test-only password, joins its own room, and sends one
room message per second. The Python benchmark under `stress-test/` additionally
creates accepted friend pairs for private-message mode. Account and friendship
setup occurs before its timed message phase.

```sh
./build/bin/stress_client --clients 1000 --duration 60 --csv stress_results.csv
```

Useful options:

```text
--clients N
--duration SECONDS
--host HOST
--port PORT
--csv PATH
```

The CSV contains:

```text
clients,duration_seconds,elapsed_seconds,connection_attempts,successful_connections,failed_connections,connection_success_rate,messages_sent,messages_received,average_latency_us,throughput_messages_per_second
```

For a quick smoke test on a laptop, run fewer clients:

```sh
./build/bin/stress_client --clients 20 --duration 5 --csv stress_results_smoke.csv
```

## Run

Start the server in one terminal:

```sh
./build/bin/chat_server
```

Start one or more CLI clients in other terminals:

```sh
./build/bin/chat_client
```

The Qt GUI client defaults to the local TLS test entry at `localhost:9443` from
`qt-client/src/ClientConfig.h`. For a locally generated CA, set
`CHATSERVICE_CA_CERT` to its PEM certificate. Leave it unset for certificates
already trusted by the operating system. The client validates both the chain
and host name and has no plaintext fallback.

Start the WebSocket gateway in another terminal:

```sh
cd ws-gateway
export CHATSERVICE_INTERNAL_SECRET='<same value used by chat_server>'
export WS_ALLOWED_ORIGINS='http://127.0.0.1:8080'
npm start
```

With the default configuration, the gateway listens on `ws://127.0.0.1:9000` and connects to `127.0.0.1:8888` for the C++ server. In production, Nginx exposes the gateway through `/ws`; port 9000 remains private.

Serve the browser client from the explicitly allowed local origin:

```sh
python3 -m http.server 8080 --directory web-client
```

Opening the page directly from `file://` produces an opaque browser Origin and
is intentionally rejected. When served through HTTP(S), the page derives the
WebSocket URL from the current host and `/ws`.

Example session:

```text
REGISTER alice password123 Alice
LOGIN alice password123
CREATE_ROOM lobby
JOIN lobby
ROOM_MSG lobby hello room
PRIVATE bob hello
LOGOUT
```

Type `/quit` or press Ctrl-D to exit the client. Disconnecting removes that
connection from online/room state but intentionally keeps its database token
valid for reconnect; explicit `LOGOUT` revokes the current token.

## Existing Deployment Notes (Not Updated By This Local Phase)

The following paths describe the repository's deployment templates and prior
deployment shape. Phase 1 did not inspect, restart, migrate, or update the live
host, so they are not evidence of current production state.

The production browser client is served from:

```text
Domain:   https://aletheia6.top
Web root: /var/www/aletheia-chat
Gateway:  127.0.0.1:9000
Server:   127.0.0.1:8888 from the gateway
```

These historical values are invalid and must not be used. The current local
transport shape is:

```text
Browser -> HTTPS / WSS -> Nginx -> 127.0.0.1:9000 -> 127.0.0.1:8888
Qt      -> validated TLS entry ------------------------> 127.0.0.1:8888
CLI     -> loopback-only plaintext test ---------------> 127.0.0.1:8888
```

Deployment templates are stored under `deploy/`:

- `deploy/aletheia-chat.nginx` is the Nginx HTTPS server block and HTTP redirect.
- `deploy/chat-server.service` keeps the existing C++ server running through systemd.
- `deploy/ecosystem.config.cjs` keeps the WebSocket gateway running through PM2.

Manage the C++ server:

```sh
systemctl status chat-server
systemctl restart chat-server
journalctl -u chat-server -n 100 --no-pager
```

Manage the WebSocket gateway:

```sh
pm2 status
pm2 restart chat-ws-gateway
pm2 logs chat-ws-gateway --lines 100
pm2 save
```

Validate and reload Nginx:

```sh
nginx -t
systemctl reload nginx
```

Test the deployment:

```sh
curl -I https://aletheia6.top/
curl -I https://www.aletheia6.top/
systemctl is-active chat-server nginx
pm2 status
ss -ltnp | grep -E ':(80|443|8888|9000)\b'
```

HTTPS is managed by Certbot's Nginx integration. Certificates cover both `aletheia6.top` and `www.aletheia6.top`, HTTP redirects to HTTPS, and the unchanged frontend automatically switches from `ws://.../ws` to `wss://.../ws`.
