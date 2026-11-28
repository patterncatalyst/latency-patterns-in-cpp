#!/usr/bin/env python3
"""cyclictest-percentiles.py - turn a cyclictest histogram into percentiles.

cyclictest reports a per-microsecond-bucket histogram (one or more threads)
when run with --histogram=N. This script reads that output on stdin and prints
the sample count and the p50/p99/p99.9/max latency in microseconds, so a
cyclictest run reports a DISTRIBUTION like every other number in this repo
(see CLAUDE.md, "Measurement discipline"), not just the single Max line
cyclictest prints by itself.

Usage (host-side, after pulling the guest's cyclictest output back):

    python3 -I scripts/cyclictest-percentiles.py --prefix cyclictest_before \
        < results/cyclictest-before.raw.txt

Histogram format cyclictest emits (one data row per bucket):

    <bucket-us> <count-thread0> [<count-thread1> ...]

Comment lines begin with '#'. A trailing "# Max Latencies:" / "# Histogram
Overflows:" block is ignored for the percentile math; overflow counts, if
present, are added to the total and attributed to the max bucket so a long tail
is never silently dropped.
"""

from __future__ import annotations

import argparse
import sys


def parse_histogram(text: str) -> list[int]:
    """Return a list where index = latency bucket (us), value = sample count."""
    counts: dict[int, int] = {}
    overflow = 0
    for line in text.splitlines():
        stripped = line.strip()
        if not stripped:
            continue
        if stripped.startswith("#"):
            # "# Histogram Overflows: 3" (or per-thread "3 0 1") -> tail samples
            low = stripped.lower()
            if "overflow" in low:
                for tok in stripped.replace(":", " ").split():
                    if tok.isdigit():
                        overflow += int(tok)
            continue
        parts = stripped.split()
        if len(parts) < 2 or not parts[0].isdigit():
            continue
        bucket = int(parts[0])
        total = 0
        for tok in parts[1:]:
            if tok.isdigit():
                total += int(tok)
        counts[bucket] = counts.get(bucket, 0) + total
    if not counts:
        return []
    top = max(counts)
    series = [counts.get(i, 0) for i in range(top + 1)]
    if overflow:
        series[top] += overflow
    return series


def percentile(series: list[int], q: float) -> int:
    """Smallest bucket whose cumulative count reaches quantile q (0..1)."""
    total = sum(series)
    if total == 0:
        return 0
    target = q * total
    cumulative = 0
    for bucket, count in enumerate(series):
        cumulative += count
        if cumulative >= target:
            return bucket
    return len(series) - 1


def max_bucket(series: list[int]) -> int:
    for bucket in range(len(series) - 1, -1, -1):
        if series[bucket] > 0:
            return bucket
    return 0


def main(argv: list[str]) -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument(
        "--prefix",
        default="cyclictest",
        help="label prefix for the emitted key=value lines",
    )
    args = parser.parse_args(argv)

    series = parse_histogram(sys.stdin.read())
    if not series:
        print(f"{args.prefix}_error=no histogram data on stdin", file=sys.stderr)
        return 1

    total = sum(series)
    print(f"{args.prefix}_sample_count={total}")
    print(f"{args.prefix}_p50_us={percentile(series, 0.50)}")
    print(f"{args.prefix}_p99_us={percentile(series, 0.99)}")
    print(f"{args.prefix}_p999_us={percentile(series, 0.999)}")
    print(f"{args.prefix}_max_us={max_bucket(series)}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main(sys.argv[1:]))
