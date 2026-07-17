#!/usr/bin/env bash

set -euo pipefail

repo_root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "$repo_root"

server_bin="${CHAT_SERVER_BIN:-$repo_root/build-phase9-validation/bin/chat_server}"
stress_bin="${CHAT_STRESS_BIN:-$repo_root/build-phase9-validation/bin/stress_client}"
database="$repo_root/build-phase9-validation/stress-e2e.sqlite3"
results_dir="$repo_root/build-phase9-validation/stress-results"
cpp_csv="$results_dir/cpp_stress.csv"

case "$database" in
  "$repo_root"/build-*/*.sqlite3) ;;
  *) echo "unsafe validation database path" >&2; exit 2 ;;
esac
case "$results_dir" in
  "$repo_root"/build-*/stress-results) ;;
  *) echo "unsafe validation result path" >&2; exit 2 ;;
esac

if [[ ! -x "$server_bin" || ! -x "$stress_bin" ]]; then
  echo "fresh chat_server and stress_client builds are required" >&2
  exit 2
fi

rm -f "$database" "$database-wal" "$database-shm"
rm -rf "$results_dir"
mkdir -p "$results_dir"

"$server_bin" --db "$database" >/tmp/chatservice-phase9-stress-server.log 2>&1 &
server_pid=$!

cleanup() {
  kill "$server_pid" 2>/dev/null || true
  wait "$server_pid" 2>/dev/null || true
  rm -f "$database" "$database-wal" "$database-shm"
}
trap cleanup EXIT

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
    break
  fi
  sleep 0.1
done
kill -0 "$server_pid"

"$stress_bin" \
  --clients 20 \
  --duration 10 \
  --host 127.0.0.1 \
  --port 8888 \
  --csv "$cpp_csv"

python3 stress-test/stress_test.py \
  --host 127.0.0.1 \
  --port 8888 \
  --users 20 \
  --rooms 4 \
  --duration 20 \
  --message-rate 1 \
  --mode mixed \
  --connect-concurrency 5 \
  --server-pid "$server_pid" \
  --results-dir "$results_dir" \
  --result-name phase9_mixed_20u

CPP_CSV="$cpp_csv" RESULTS_DIR="$results_dir" python3 - <<'PY'
import csv
import json
import os
from pathlib import Path

with Path(os.environ["CPP_CSV"]).open(newline="", encoding="utf-8") as handle:
    cpp = next(csv.DictReader(handle))
if int(cpp["successful_connections"]) != int(cpp["clients"]):
    raise SystemExit("C++ stress client did not connect every client")
if int(cpp["messages_sent"]) <= 0 or int(cpp["messages_received"]) <= 0:
    raise SystemExit("C++ stress client did not exchange messages")

summary_path = Path(os.environ["RESULTS_DIR"]) / "latest_summary.json"
summary = json.loads(summary_path.read_text(encoding="utf-8"))
if summary["laggy"]:
    raise SystemExit("Python stress result is laggy: " +
                     ", ".join(summary["laggy_reasons"]))
print(json.dumps({
    "connected_users": summary["successful_connections"],
    "sent": summary["total_messages_sent"],
    "deliveries": summary["unique_message_deliveries"],
    "loss_percent": summary["message_loss_rate_percent"],
    "p95_ms": summary["p95_latency_ms"],
    "p99_ms": summary["p99_latency_ms"],
    "laggy": summary["laggy"],
}, sort_keys=True))
PY
