#!/usr/bin/env bash

set -euo pipefail

repo_root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "$repo_root"

server_bin="${CHAT_SERVER_BIN:-$repo_root/build-phase9-validation/bin/chat_server}"
database="${CHAT_TEST_DB_PATH:-$repo_root/build-phase9-validation/full-e2e.sqlite3}"

case "$database" in
  "$repo_root"/build-*.sqlite3|"$repo_root"/build-*/*.sqlite3) ;;
  *)
    echo "CHAT_TEST_DB_PATH must stay under a repository build-* path" >&2
    exit 2
    ;;
esac

if [[ ! -x "$server_bin" ]]; then
  echo "chat server binary is not executable: $server_bin" >&2
  exit 2
fi

rm -f "$database" "$database-wal" "$database-shm"
export CHATSERVICE_INTERNAL_SECRET=phase9-local-validation-secret-123456
"$server_bin" --db "$database" >/tmp/chatservice-phase9-e2e.log 2>&1 &
server_pid=$!

cleanup() {
  kill "$server_pid" 2>/dev/null || true
  wait "$server_pid" 2>/dev/null || true
  rm -f "$database" "$database-wal" "$database-shm"
}
trap cleanup EXIT

ready=0
for _ in $(seq 1 50); do
  if node - <<'NODE'
const net = require('node:net');
const socket = net.createConnection({ host: '127.0.0.1', port: 8888 });
socket.once('connect', () => {
  socket.destroy();
  process.exit(0);
});
socket.once('error', () => process.exit(1));
NODE
  then
    ready=1
    break
  fi
  sleep 0.1
done

if [[ "$ready" -ne 1 ]] || ! kill -0 "$server_pid" 2>/dev/null; then
  echo "chat server did not become ready" >&2
  cat /tmp/chatservice-phase9-e2e.log >&2 || true
  exit 1
fi

node tests/e2e_protocol_test.js
node tests/session_management_e2e_test.js
node tests/blocking_e2e_test.js
node tests/message_lifecycle_e2e_test.js
