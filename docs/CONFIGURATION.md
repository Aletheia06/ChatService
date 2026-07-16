# ChatService Configuration Boundaries

This file is the concise source of truth for runtime and CI configuration.
Defaults are for local development only. The cloud target remains
`UNKNOWN / BLOCKED`; values from repository history are not an authorized
target and must not be executed without the gate in
`deploy/TARGET_STATUS.md`.

## C++ server

| Setting | Source | Default and boundary |
|---|---|---|
| Listen host/port | `common/Config.h` | `127.0.0.1:8888`; compile-time loopback plaintext backend, not an environment-controlled public listener |
| Worker threads | `common/Config.h` | `4`; compile-time process setting |
| Metrics interval | `common/Config.h` | `5` seconds; process log snapshot only, not monitoring or alerting |
| Database path | `--db`, then `CHATSERVICE_DB_PATH` | CLI flag overrides the environment; otherwise `chat_history.sqlite3` |
| Internal gateway secret | `CHATSERVICE_INTERNAL_SECRET` | No usable default; file registration/download authorization require the same non-committed value of at least 32 characters in server and gateway |

Native remote clients use the TLS entry in `tools/tls-proxy.js`. Its required
`TLS_CERT_FILE` and `TLS_KEY_FILE` stay outside Git. `TLS_LISTEN_HOST` and
`TLS_LISTEN_PORT` default to `127.0.0.1:9443`; `CHAT_TCP_HOST` is rejected
unless it is loopback, and `CHAT_TCP_PORT` defaults to `8888`.

## WebSocket and upload gateway

Unset positive-integer settings use the local defaults below. If a setting is
present but malformed, zero, fractional, unsafe, or outside its stated range,
`require('./config')` fails immediately instead of silently selecting a
different value.

| Environment variable | Local default | Boundary |
|---|---:|---|
| `WS_HOST` / `WS_PORT` | `127.0.0.1` / `9000` | Port 1-65535 |
| `WS_MAX_PAYLOAD_BYTES` | `65536` | Positive integer |
| `WS_ALLOWED_ORIGINS` | empty | Comma-separated exact HTTP(S) origins; empty rejects every WebSocket upgrade, wildcard is invalid |
| `WS_HEARTBEAT_INTERVAL_MS` | `30000` | Positive integer no greater than Node's `2147483647ms` timer limit |
| `WS_HEARTBEAT_TIMEOUT_MS` | `60000` | Must exceed the interval and stay within the Node timer limit |
| `CHAT_TCP_HOST` / `CHAT_TCP_PORT` | `127.0.0.1` / `8888` | Backend port 1-65535 |
| `CHAT_TCP_MAX_LINE_BYTES` | `262144` | Positive integer |
| `GATEWAY_MAX_QUEUED_MESSAGES` | `100` | Positive integer |
| `UPLOAD_DIR` | `ws-gateway/uploads` | Resolved absolute path; production must use an explicitly managed writable path |
| `PUBLIC_UPLOAD_BASE_URL` | `/uploads` | URL prefix only; signed download authorization remains mandatory |
| `MAX_UPLOAD_BYTES` | `26214400` | Positive integer; C++ metadata validation also caps files at 25 MiB |
| `BACKEND_HTTP_TIMEOUT_MS` | `5000` | Positive integer within the Node timer limit |
| `DOWNLOAD_URL_TTL_SECONDS` | `300` | Integer from 1 through 3600 |
| `CORS_ORIGIN` | `*` | Local fallback; production template selects an exact allowed origin |
| `CHATSERVICE_INTERNAL_SECRET` | empty | Empty keeps text/WebSocket service available but makes upload/download endpoints fail closed |

## Deployment template inputs

`deploy/ecosystem.config.cjs` has no target-path or public TLS defaults. It
requires absolute Linux values for `CHATSERVICE_INSTALL_DIR`,
`CHATSERVICE_STATE_DIR`, `TLS_CERT_FILE`, and `TLS_KEY_FILE`, plus explicit
`TLS_LISTEN_HOST`, `TLS_LISTEN_PORT`, `WS_ALLOWED_ORIGINS`, and the shared
`CHATSERVICE_INTERNAL_SECRET`. The tokenized systemd and Nginx files remain
non-executable until every `@TOKEN@` is rendered from a newly confirmed target
inventory.

## Qt client

The Qt client defaults to TLS `localhost:9443` in
`qt-client/src/ClientConfig.h`. The host and port are user-editable in the
login screen. `CHATSERVICE_CA_CERT` optionally points to a test CA PEM; normal
public certificates use the operating-system trust store. Certificate or host
verification is never disabled.

## Continuous integration

`.github/workflows/ci.yml` runs on pushes and pull requests with read-only
repository permissions and bounded timeouts:

- a clean Ubuntu C++ configure/build plus CTest (protocol, database, and unit tests);
- a clean Ubuntu Qt configure/build, including the TLS probe target;
- Node 24 gateway dependency installation, syntax checks, tests, and local
  deployment-template policy checks.

The workflow performs no deployment, SSH, file synchronization, pressure test,
or production service access and reads no production secrets. Local template
checks do not authorize a cloud target.
