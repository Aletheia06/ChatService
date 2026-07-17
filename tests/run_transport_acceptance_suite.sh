#!/usr/bin/env bash

set -euo pipefail

repo_root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "$repo_root"

server_bin="${CHAT_SERVER_BIN:-$repo_root/build-phase9-validation/bin/chat_server}"
database="$repo_root/build-phase9-validation/transport-e2e.sqlite3"
upload_dir="$repo_root/build-phase9-validation/transport-uploads"

case "$database" in
  "$repo_root"/build-*/*.sqlite3) ;;
  *) echo "unsafe validation database path" >&2; exit 2 ;;
esac
case "$upload_dir" in
  "$repo_root"/build-*/transport-uploads) ;;
  *) echo "unsafe validation upload path" >&2; exit 2 ;;
esac

if [[ ! -x "$server_bin" ]]; then
  echo "chat server binary is not executable: $server_bin" >&2
  exit 2
fi
rm -f "$database" "$database-wal" "$database-shm"
rm -rf "$upload_dir"
mkdir -p "$upload_dir"

export CHATSERVICE_INTERNAL_SECRET=phase9-transport-validation-secret-123456
"$server_bin" --db "$database" >/tmp/chatservice-phase9-transport-server.log 2>&1 &
server_pid=$!

WS_ALLOWED_ORIGINS=http://127.0.0.1:8080 \
UPLOAD_DIR="$upload_dir" \
CORS_ORIGIN=http://127.0.0.1:8080 \
node ws-gateway/server.js >/tmp/chatservice-phase9-transport-gateway.log 2>&1 &
gateway_pid=$!

cleanup() {
  kill "$gateway_pid" "$server_pid" 2>/dev/null || true
  wait "$gateway_pid" 2>/dev/null || true
  wait "$server_pid" 2>/dev/null || true
  rm -f "$database" "$database-wal" "$database-shm"
  rm -rf "$upload_dir"
}
trap cleanup EXIT

wait_for_port() {
  local port="$1"
  for _ in $(seq 1 50); do
    if PORT="$port" node - <<'NODE'
const net = require('node:net');
const socket = net.createConnection({
  host: '127.0.0.1',
  port: Number(process.env.PORT)
});
socket.once('connect', () => {
  socket.destroy();
  process.exit(0);
});
socket.once('error', () => process.exit(1));
NODE
    then
      return 0
    fi
    sleep 0.1
  done
  return 1
}

if ! wait_for_port 8888; then
  cat /tmp/chatservice-phase9-transport-server.log >&2 || true
  exit 1
fi
if ! wait_for_port 9000; then
  cat /tmp/chatservice-phase9-transport-gateway.log >&2 || true
  exit 1
fi

CHAT_TEST_UPLOAD_BASE=http://127.0.0.1:9000 \
  node tests/e2e_http_upload_test.js

CHAT_TEST_REAL_SERVER=1 CHAT_TEST_TCP_PORT=8888 \
  node --test tests/tls_proxy_test.js
