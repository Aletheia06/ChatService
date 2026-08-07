#!/usr/bin/env python3
"""Saturation scan for ChatService.

Ramps the offered load (target QPS) level by level and records, for each
level, the achieved QPS / TPS, latency percentiles (p50/p95/p99/p999/p9999),
server CPU / RSS utilisation, and loss / error rates.  Stops at the first
level that crosses a saturation signal and reports the saturation point.

Saturation signals (any of):
  * server CPU sustained high (>= --cpu-threshold for --cpu-lag-seconds)
  * server average CPU >= --cpu-threshold
  * p99 latency >= --p99-threshold ms
  * message loss rate > --loss-threshold percent
  * connection failure rate > --conn-failure-threshold percent
  * unexpected disconnects

Each level runs the existing stress_test.py benchmark as a subprocess, so the
measurement semantics (reservoir-sampled percentiles, delivered-message
accounting, resource sampling) are shared with the single-level benchmark.

Load shaping:
  * strategy=rate:  --users stays fixed, message_rate = qps / users.
  * strategy=users: --message-rate stays fixed, users = qps / message_rate.

QPS is the offered request rate (messages sent into the server per second);
TPS is the completed delivery rate (unique messages broadcast to recipients
per second).  In room mode TPS = QPS * average fan-out.
"""

from __future__ import annotations

import argparse
import csv
import json
import math
import os
import subprocess
import sys
import time
from io import StringIO
from datetime import datetime, timezone
from pathlib import Path
from typing import Any


DEFAULT_QPS_LEVELS = (200, 400, 800, 1600, 3200, 6400)


def positive_int(value: str) -> int:
    parsed = int(value)
    if parsed <= 0:
        raise argparse.ArgumentTypeError("must be greater than zero")
    return parsed


def nonnegative_int(value: str) -> int:
    parsed = int(value)
    if parsed < 0:
        raise argparse.ArgumentTypeError("must be zero or greater")
    return parsed


def positive_float(value: str) -> float:
    parsed = float(value)
    if parsed <= 0:
        raise argparse.ArgumentTypeError("must be greater than zero")
    return parsed


def nonnegative_float(value: str) -> float:
    parsed = float(value)
    if parsed < 0:
        raise argparse.ArgumentTypeError("must be zero or greater")
    return parsed


def parse_qps_levels(value: str) -> list[int]:
    try:
        levels = [int(item.strip()) for item in value.split(",") if item.strip()]
    except ValueError as exc:
        raise argparse.ArgumentTypeError(
            "qps levels must be comma-separated integers"
        ) from exc
    if not levels or any(level <= 0 for level in levels):
        raise argparse.ArgumentTypeError("all qps levels must be greater than zero")
    if any(current >= following for current, following in zip(levels, levels[1:])):
        raise argparse.ArgumentTypeError("qps levels must be strictly increasing")
    return levels


def build_parser() -> argparse.ArgumentParser:
    parser = argparse.ArgumentParser(
        description=(
            "Ramp offered load against ChatService and locate the saturation "
            "point (QPS ceiling, p99 inflection, CPU saturation)."
        )
    )
    parser.add_argument("--host", default="127.0.0.1")
    parser.add_argument("--port", type=positive_int, default=8888)
    parser.add_argument(
        "--mode",
        choices=("connect_only", "private", "room", "mixed"),
        default="room",
    )
    parser.add_argument(
        "--strategy",
        choices=("rate", "users"),
        default="rate",
        help=(
            "rate: fix --users and ramp message_rate = qps/users; "
            "users: fix --message-rate and ramp --users = qps/rate"
        ),
    )
    parser.add_argument("--users", type=positive_int, default=200)
    parser.add_argument("--message-rate", type=nonnegative_float, default=1.0)
    parser.add_argument(
        "--qps-levels",
        type=parse_qps_levels,
        default=list(DEFAULT_QPS_LEVELS),
        help="offered QPS at each level (strictly increasing)",
    )
    parser.add_argument("--rooms", type=positive_int, default=10)
    parser.add_argument(
        "--duration-per-level", type=positive_float, default=45.0
    )
    parser.add_argument("--grace-period", type=nonnegative_float, default=2.0)
    parser.add_argument(
        "--inter-level-pause", type=nonnegative_float, default=3.0
    )
    parser.add_argument("--connect-concurrency", type=nonnegative_int, default=0)
    parser.add_argument(
        "--server-pid",
        type=positive_int,
        help="PID of chat_server; enables server CPU/RSS sampling",
    )
    parser.add_argument(
        "--auto-discover-server",
        action="store_true",
        help="find chat_server by process name via psutil (if installed)",
    )
    parser.add_argument("--resource-interval", type=positive_float, default=1.0)
    parser.add_argument("--cpu-threshold", type=positive_float, default=90.0)
    parser.add_argument("--cpu-lag-seconds", type=positive_float, default=5.0)
    parser.add_argument("--p99-threshold", type=positive_float, default=1000.0)
    parser.add_argument("--loss-threshold", type=positive_float, default=1.0)
    parser.add_argument(
        "--conn-failure-threshold", type=positive_float, default=1.0
    )
    parser.add_argument(
        "--results-dir",
        default=str(Path(__file__).resolve().parent / "results"),
    )
    parser.add_argument("--continue-on-error", action="store_true")
    parser.add_argument(
        "--log-level",
        choices=("DEBUG", "INFO", "WARNING", "ERROR"),
        default="INFO",
    )
    parser.add_argument("--seed", type=int, default=20260618)
    return parser


def discover_server_pid() -> int | None:
    try:
        import psutil  # type: ignore
    except ImportError:
        return None
    for process in psutil.process_iter(["name", "cmdline"]):
        try:
            name = (process.info["name"] or "").lower()
            command_line = " ".join(process.info["cmdline"] or [])
        except (psutil.NoSuchProcess, psutil.AccessDenied):
            continue
        if "chat_server" in name or "chat_server" in command_line:
            return process.pid
    return None


def offered_load(args: argparse.Namespace, qps: int) -> tuple[int, float]:
    """Return (users, per-user message rate) that targets the given QPS."""
    if args.strategy == "rate":
        users = args.users
        rate = qps / users
        return users, rate
    rate = args.message_rate
    users = max(1, int(math.ceil(qps / rate)))
    return users, rate


def atomic_write(path: Path, text: str) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    temporary = path.with_suffix(path.suffix + ".tmp")
    temporary.write_text(text, encoding="utf-8", newline="")
    os.replace(temporary, path)


def saturation_reasons(row: dict[str, Any], args: argparse.Namespace) -> list[str]:
    reasons: list[str] = []
    if row.get("server_cpu_sustained_high"):
        reasons.append(
            f"cpu_sustained_high_ge_{args.cpu_threshold:g}_percent"
        )
    cpu_average = row.get("server_cpu_average_percent")
    if cpu_average is not None and cpu_average >= args.cpu_threshold:
        reasons.append(f"cpu_average_ge_{args.cpu_threshold:g}_percent")
    p99 = row.get("p99_latency_ms")
    if p99 is not None and p99 >= args.p99_threshold:
        reasons.append(f"p99_ge_{args.p99_threshold:g}_ms")
    loss = row.get("message_loss_rate_percent")
    if loss is not None and loss > args.loss_threshold:
        reasons.append(f"message_loss_gt_{args.loss_threshold:g}_percent")
    connection_failure = row.get("connection_failure_rate_percent")
    if connection_failure is not None and connection_failure > args.conn_failure_threshold:
        reasons.append(
            f"connection_failure_gt_{args.conn_failure_threshold:g}_percent"
        )
    if row.get("unexpected_disconnect_count"):
        reasons.append("unexpected_disconnects")
    return reasons


def level_row(
    summary: dict[str, Any], args: argparse.Namespace, qps: int
) -> dict[str, Any]:
    reasons = saturation_reasons(summary, args)
    row: dict[str, Any] = {
        "target_qps": qps,
        "users": summary.get("total_users_requested"),
        "message_rate_per_user": summary.get("message_rate_per_sending_user"),
        "mode": summary.get("mode"),
        "active_users": summary.get("active_users"),
        "sent_qps": summary.get("sent_throughput_messages_per_second"),
        "delivered_tps": summary.get("received_throughput_deliveries_per_second"),
        "average_latency_ms": summary.get("average_latency_ms"),
        "p50_latency_ms": summary.get("p50_latency_ms"),
        "p95_latency_ms": summary.get("p95_latency_ms"),
        "p99_latency_ms": summary.get("p99_latency_ms"),
        "p999_latency_ms": summary.get("p999_latency_ms"),
        "p9999_latency_ms": summary.get("p9999_latency_ms"),
        "max_latency_ms": summary.get("max_latency_ms"),
        "latency_samples_seen": summary.get("latency_samples_seen"),
        "server_cpu_average_percent": summary.get("server_cpu_average_percent"),
        "server_cpu_max_percent": summary.get("server_cpu_max_percent"),
        "server_cpu_sustained_high": bool(summary.get("server_cpu_sustained_high")),
        "server_rss_average_bytes": summary.get("server_rss_average_bytes"),
        "server_rss_max_bytes": summary.get("server_rss_max_bytes"),
        "message_loss_rate_percent": summary.get("message_loss_rate_percent"),
        "connection_failure_rate_percent": summary.get(
            "connection_failure_rate_percent"
        ),
        "unexpected_disconnect_count": summary.get("unexpected_disconnect_count"),
        "saturated": bool(reasons),
        "saturation_reasons": "|".join(reasons),
    }
    return row


def run_level(
    script: Path,
    args: argparse.Namespace,
    qps: int,
    server_pid: int | None,
    results_dir: Path,
    run_timestamp: str,
) -> dict[str, Any]:
    users, message_rate = offered_load(args, qps)
    result_name = f"saturation_{run_timestamp}_{args.mode}_{qps}qps"
    command = [
        sys.executable,
        str(script),
        "--host",
        args.host,
        "--port",
        str(args.port),
        "--users",
        str(users),
        "--rooms",
        str(args.rooms),
        "--duration",
        str(args.duration_per_level),
        "--message-rate",
        f"{message_rate:g}",
        "--mode",
        args.mode,
        "--grace-period",
        str(args.grace_period),
        "--connect-concurrency",
        str(args.connect_concurrency),
        "--resource-interval",
        str(args.resource_interval),
        "--cpu-lag-threshold",
        str(args.cpu_threshold),
        "--cpu-lag-seconds",
        str(args.cpu_lag_seconds),
        "--seed",
        str(args.seed),
        "--results-dir",
        str(results_dir),
        "--result-name",
        result_name,
        "--log-level",
        args.log_level,
    ]
    if server_pid is not None:
        command.extend(("--server-pid", str(server_pid)))

    print(
        f"\n=== Level: target QPS {qps} "
        f"(users={users} rate={message_rate:g}/s) ===",
        flush=True,
    )
    completed = subprocess.run(command, check=False)
    summary_path = results_dir / f"{result_name}_summary.json"
    if completed.returncode != 0 or not summary_path.exists():
        row: dict[str, Any] = {
            "target_qps": qps,
            "users": users,
            "message_rate_per_user": f"{message_rate:g}",
            "mode": args.mode,
            "saturated": True,
            "saturation_reasons": "level_failed_to_run",
        }
        print(
            f"benchmark failed for QPS {qps} (exit {completed.returncode})",
            file=sys.stderr,
        )
        return row
    summary = json.loads(summary_path.read_text(encoding="utf-8"))
    return level_row(summary, args, qps)


def write_outputs(
    results_dir: Path,
    run_timestamp: str,
    args: argparse.Namespace,
    rows: list[dict[str, Any]],
    saturation_point: dict[str, Any] | None,
    max_healthy: dict[str, Any] | None,
) -> tuple[Path, Path]:
    report = {
        "created_at_utc": datetime.now(timezone.utc).isoformat(),
        "host": args.host,
        "port": args.port,
        "mode": args.mode,
        "strategy": args.strategy,
        "duration_per_level_seconds": args.duration_per_level,
        "cpu_threshold_percent": args.cpu_threshold,
        "cpu_lag_seconds": args.cpu_lag_seconds,
        "p99_threshold_ms": args.p99_threshold,
        "loss_threshold_percent": args.loss_threshold,
        "conn_failure_threshold_percent": args.conn_failure_threshold,
        "saturation_point": saturation_point,
        "max_healthy_level": max_healthy,
        "levels": rows,
    }
    name = f"saturation_{run_timestamp}_{args.mode}"
    json_path = results_dir / f"{name}_report.json"
    csv_path = results_dir / f"{name}_summary.csv"
    atomic_write(json_path, json.dumps(report, indent=2, ensure_ascii=False) + "\n")
    atomic_write(
        results_dir / "latest_saturation_report.json",
        json.dumps(report, indent=2, ensure_ascii=False) + "\n",
    )

    from io import StringIO

    output = StringIO(newline="")
    if rows:
        fieldnames = list(rows[0].keys())
        writer = csv.DictWriter(output, fieldnames=fieldnames)
        writer.writeheader()
        writer.writerows(rows)
    atomic_write(csv_path, output.getvalue())
    atomic_write(results_dir / "latest_saturation_summary.csv", output.getvalue())
    return json_path, csv_path


def format_metric(value: Any, digits: int = 2) -> str:
    if value is None:
        return "n/a"
    if isinstance(value, float):
        return f"{value:.{digits}f}"
    return str(value)


def print_table(rows: list[dict[str, Any]]) -> None:
    header = (
        f"{'qps':>6} {'users':>6} {'sent_qps':>9} {'tps':>9} "
        f"{'p50':>7} {'p99':>7} {'p999':>8} {'cpu_avg':>8} {'cpu_max':>8} "
        f"{'rss_max':>10} {'loss%':>6} {'sat':>4}"
    )
    print(header)
    print("-" * len(header))
    for row in rows:
        print(
            f"{format_metric(row.get('target_qps')):>6} "
            f"{format_metric(row.get('users')):>6} "
            f"{format_metric(row.get('sent_qps')):>9} "
            f"{format_metric(row.get('delivered_tps')):>9} "
            f"{format_metric(row.get('p50_latency_ms')):>7} "
            f"{format_metric(row.get('p99_latency_ms')):>7} "
            f"{format_metric(row.get('p999_latency_ms')):>8} "
            f"{format_metric(row.get('server_cpu_average_percent')):>8} "
            f"{format_metric(row.get('server_cpu_max_percent')):>8} "
            f"{format_metric(row.get('server_rss_max_bytes'), 0):>10} "
            f"{format_metric(row.get('message_loss_rate_percent')):>6} "
            f"{'yes' if row.get('saturated') else 'no':>4}"
        )


def print_saturation_report(
    rows: list[dict[str, Any]], args: argparse.Namespace
) -> None:
    saturated_rows = [row for row in rows if row.get("saturated")]
    first_saturated = saturated_rows[0] if saturated_rows else None
    healthy_rows = [row for row in rows if not row.get("saturated")]
    max_healthy = healthy_rows[-1] if healthy_rows else None

    print("\nSaturation report")
    if first_saturated is None:
        print(
            f"  no saturation reached up to {rows[-1]['target_qps']} QPS; "
            "raise --qps-levels or extend --duration-per-level"
        )
    else:
        print(
            f"  saturation point: {first_saturated['target_qps']} QPS "
            f"(users={first_saturated.get('users')}) "
            f"reasons=[{first_saturated.get('saturation_reasons')}]"
        )
        if max_healthy is not None:
            print(
                f"  max healthy level: {max_healthy['target_qps']} QPS "
                f"sent={format_metric(max_healthy.get('sent_qps'))} "
                f"tps={format_metric(max_healthy.get('delivered_tps'))} "
                f"p50={format_metric(max_healthy.get('p50_latency_ms'))}ms "
                f"p99={format_metric(max_healthy.get('p99_latency_ms'))}ms "
                f"p999={format_metric(max_healthy.get('p999_latency_ms'))}ms "
                f"cpu_avg={format_metric(max_healthy.get('server_cpu_average_percent'))}%"
            )
        else:
            print("  no healthy level recorded; the first level already saturated")
        print(
            "  saturation capacities: "
            f"sent_qps={format_metric(first_saturated.get('sent_qps'))} "
            f"tps={format_metric(first_saturated.get('delivered_tps'))} "
            f"p99={format_metric(first_saturated.get('p99_latency_ms'))}ms "
            f"cpu_avg={format_metric(first_saturated.get('server_cpu_average_percent'))}% "
            f"rss_max={format_metric(first_saturated.get('server_rss_max_bytes'), 0)}B"
        )
    return first_saturated, max_healthy


def main() -> int:
    args = build_parser().parse_args()
    script = Path(__file__).resolve().parent / "stress_test.py"
    results_dir = Path(args.results_dir).resolve()
    results_dir.mkdir(parents=True, exist_ok=True)
    run_timestamp = datetime.now(timezone.utc).strftime("%Y%m%dT%H%M%SZ")

    server_pid = args.server_pid
    if server_pid is None and args.auto_discover_server:
        server_pid = discover_server_pid()
        if server_pid is None:
            print(
                "warning: --auto-discover-server found no chat_server process; "
                "server CPU/RSS sampling will be disabled",
                file=sys.stderr,
            )
        else:
            print(f"auto-discovered chat_server PID {server_pid}")

    rows: list[dict[str, Any]] = []
    failed = False
    for index, qps in enumerate(args.qps_levels):
        row = run_level(script, args, qps, server_pid, results_dir, run_timestamp)
        rows.append(row)
        print_table(rows)

        if row.get("saturation_reasons") == "level_failed_to_run":
            print(
                f"stopping: level {qps} QPS failed to run",
                file=sys.stderr,
            )
            failed = True
            break
        if row.get("saturated") and not args.continue_on_error:
            print("stopping: saturation reached and --continue-on-error is off")
            break
        if index != len(args.qps_levels) - 1 and args.inter_level_pause > 0:
            print(
                f"pausing {args.inter_level_pause:g}s before next level...",
                flush=True,
            )
            time.sleep(args.inter_level_pause)

    first_saturated, max_healthy = print_saturation_report(rows, args)
    json_path, csv_path = write_outputs(
        results_dir, run_timestamp, args, rows, first_saturated, max_healthy
    )
    print(f"  report JSON: {json_path}")
    print(f"  summary CSV: {csv_path}")
    return 1 if failed else 0


if __name__ == "__main__":
    raise SystemExit(main())