# Remote Ubuntu run book: build, start, and load-test the chat server

This is the step-by-step manual for running the benchmark and the saturation
scan **on a remote Ubuntu server over SSH**. It assumes Ubuntu 22.04/24.04 on
the remote host, root or sudo access, and that either the repository is already
checked out there or you can clone it.

The load generator and the server run **on the same host** in this manual.
That is acceptable on a multi-core box for relative/threshold measurements, but
see "Same-host vs separate load generator" below before trusting the absolute
numbers.

---

## 0. Sync the code to the remote server

```bash
# If not already present:
git clone <your-repo-url> ChatService
cd ChatService

# If it is present, update it (this brings in the saturation_test.py script):
git pull
```

The relevant files are `stress-test/stress_test.py`,
`stress-test/saturation_test.py`, and `stress-test/run_matrix.py`.

## 1. Install system dependencies

```bash
sudo apt update
sudo apt install -y cmake build-essential libboost-dev libsqlite3-dev libssl-dev python3
sudo apt install -y python3-psutil      # enables --server-pid resource sampling
```

Verify:

```bash
cmake --version | head -1
g++ --version | head -1
python3 -c "import psutil; print(psutil.__version__)"
```

## 2. Raise file-descriptor limits

1000+ concurrent TCP connections need file descriptors. Check and raise the
soft limit for your shell before starting anything:

```bash
ulimit -n
ulimit -n 65535        # or put "ulimit -n 65535" in ~/.bashrc
```

Permanent (systemd servers): `LimitNOFILE=65535` in the service unit.

## 3. Build (Release)

```bash
cd ChatService
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DCHATSERVICE_BUILD_TESTS=OFF
cmake --build build -j$(nproc)
```

Confirm the binaries:

```bash
ls -la build/bin/chat_server
```

## 4. Start the server with a dedicated benchmark database

Never use production data. Use a throwaway database under `/tmp` or a scratch
directory:

```bash
cd ChatService
./build/bin/chat_server --db /tmp/chatservice-sat.sqlite3
```

It listens on `127.0.0.1:8888` by default. Keep this shell open; the server
prints a `stats` line every 5 seconds (online users, messages/sec, average
latency, total connections).

In a **second SSH session** (or by backgrounding the server) run the tests.

To stop the load after a run, Ctrl-C the server, then clean up:

```bash
rm -f /tmp/chatservice-sat.sqlite3 /tmp/chatservice-sat.sqlite3-wal /tmp/chatservice-sat.sqlite3-shm
```

Restart from a clean database for each campaign so storage state does not leak
between runs.

## 5. Smoke test: one benchmark run

```bash
cd ChatService
SERVER_PID=$(pgrep -n chat_server)
python3 stress-test/stress_test.py \
  --host 127.0.0.1 --port 8888 \
  --users 20 --rooms 2 --duration 30 --message-rate 1 --mode room \
  --server-pid "$SERVER_PID" \
  --result-name smoke_20u
```

Read the printed summary: `connections`, `latency ms` (avg/p50/p95/p99/p999/
p9999/max), `throughput sent=... messages/s received=... deliveries/s`, and
`loss`. Output files land in `stress-test/results/`.

## 6. Saturation scan: find QPS ceiling, p99 inflection, CPU saturation

Start exploratory with a coarse ladder and short per-level duration:

```bash
SERVER_PID=$(pgrep -n chat_server)
python3 stress-test/saturation_test.py \
  --host 127.0.0.1 --port 8888 \
  --mode room \
  --strategy rate \
  --users 200 \
  --qps-levels 200,400,800,1600 \
  --duration-per-level 30 \
  --rooms 10 \
  --server-pid "$SERVER_PID"
```

The scan stops at the first saturated level and prints a table like:

```
   qps  users  sent_qps       tps     p50     p99     p999  cpu_avg  cpu_max    rss_max  loss%  sat
   200    200    199.50   1990.00    2.10   41.00   120.00    35.00    61.00   15000000   0.00   no
   400    200    398.10   3981.00    2.20   43.00   130.00    62.00    88.00   22000000   0.00   no
   800    200    799.00   7986.00    4.10  210.00   900.00    91.00    97.00   31000000   0.00  yes
```

Saturation point: 800 QPS (CPU exceeded 90%). Max healthy level: 400 QPS.

Rules of thumb for a first campaign on an unknown box:

- Start with `--qps-levels 200,400,800,1600` and `--duration-per-level 30`.
- If the first level already saturates, halve the ladder (e.g. `50,100,200`).
- If nothing saturates, extend the ladder upward and re-run.
- Once the transition is bracketed, run a fine ladder around it
  (`--qps-levels 300,350,400,450,500 --duration-per-level 60`) and repeat the
  boundary levels at least three times; report the median.

Read the full machine-readable result:

```bash
cat stress-test/results/latest_saturation_report.json
```

It contains the `saturation_point` block, the `max_healthy_level` block, and
the `levels` array with every metric per level.

## 7. What each number means

- `sent_qps`: offered request rate (chat messages written into the server per second).
- `delivered_tps`: completed fan-out delivery rate. In room mode,
  `tps = qps * average room membership`, so do not compare tps across runs with
  different room sizes.
- `p50/p95/p99/p999/p9999_latency_ms`: end-to-end latency percentiles from the
  bounded reservoir; p999/p9999 are the long-tail indicators to watch.
- `cpu_avg / cpu_max`: the server process CPU in process-percent units
  (may exceed 100 on a multithreaded process; ~100 * cores is the ceiling).
- `rss_max`: peak server memory in bytes.
- `loss%`: undelivered expected deliveries / expected.
- `sat` / `saturation_reasons`: which threshold tripped (cpu sustained /
  cpu average / p99 / loss / connection failure / unexpected disconnects).

The server-side `stats` line every 5 s gives an independent cross-check of
`online_users`, `messages_per_second`, and `average_latency_us`.

## 8. Same-host vs separate load generator

Running the generator on the same box as the server means the Python client
consumes CPU, memory, and loopback bandwidth that the server could otherwise
use. Consequences:

- Saturation tends to appear **earlier** than it would with an external load
  generator (the client starves the server).
- CPU saturation numbers are pessimistic.

For publishable capacity numbers, run `stress_test.py` / `saturation_test.py`
from a **separate machine**:

- On the server: keep the default `127.0.0.1` listener and expose it through
  the existing TLS proxy / Nginx path, or rebuild with
  `common/Config.h ::kServerHost` changed to the reachable address.
- On the generator: pass `--host <server-ip> --port 8888` (or the proxied
  port) and `--server-pid` is then unavailable (no cross-host process
  sampling) — use server-side `stats` lines and `top` for resource data.

For relative capacity changes (before/after a code change), same-host runs are
still useful as long as the generator environment is identical.

## 9. Common remote pitfalls

- **`ulimit -n` too low**: connection setup fails above a few hundred clients.
  Raise it before starting the server *and* the generator.
- **psutil missing**: `--server-pid` silently disables resource sampling; the
  scan still reports QPS/latency but CPU columns become `n/a`.
- **Reusing the database**: each run creates real users, friendships, and
  messages. Always restart with a fresh `--db` for a clean campaign.
- **Client saturation**: watch the generator itself (`top`). If the Python
  client pins a core, the offered QPS is not being delivered.
- **Comparing runs with different room layouts**: tps and fan-out change with
  `--rooms` and `--users`; keep them fixed while ramping QPS.
- **Firewall**: the default listener is loopback only; an external generator
  needs the reachable listener or the proxy path.