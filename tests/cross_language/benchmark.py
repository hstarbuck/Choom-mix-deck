#!/usr/bin/env python3
"""Paired release-mode benchmark of equivalent C++ and Rust AutoMix primitive workloads."""
import json
import math
import os
import platform
import statistics
import subprocess
import sys
from datetime import datetime, timezone

ITERATIONS = 500_000
TRIALS = 7

def execute(binary, iterations):
    result = subprocess.run([binary, "--bench", str(iterations)], text=True,
                            capture_output=True, check=False)
    if result.returncode:
        raise RuntimeError(f"{binary} exited {result.returncode}: {result.stderr}")
    fields = result.stdout.strip().split()
    if len(fields) != 4 or fields[0] != "BENCH":
        raise RuntimeError(f"unexpected benchmark output from {binary}: {result.stdout!r}")
    count, seconds, checksum = int(fields[1]), float(fields[2]), float(fields[3])
    if count != iterations or not math.isfinite(seconds) or seconds <= 0 or not math.isfinite(checksum):
        raise RuntimeError(f"invalid benchmark result from {binary}: {result.stdout!r}")
    return {"seconds": seconds, "checksum": checksum}

def main():
    if len(sys.argv) != 3:
        raise SystemExit("usage: benchmark.py CPP_REFERENCE RUST_CANDIDATE")
    cpp_exe, rust_exe = sys.argv[1:3]
    # Warm both implementations before collecting paired measurements.
    execute(cpp_exe, 25_000)
    execute(rust_exe, 25_000)
    rows = []
    for trial in range(TRIALS):
        order = [("cpp", cpp_exe), ("rust", rust_exe)]
        if trial % 2:
            order.reverse()
        values = {}
        for name, binary in order:
            values[name] = execute(binary, ITERATIONS)
        if not math.isclose(values["cpp"]["checksum"], values["rust"]["checksum"],
                            rel_tol=1e-10, abs_tol=1e-10):
            raise RuntimeError(f"benchmark workload checksum mismatch on trial {trial}: {values}")
        rows.append({"trial": trial + 1, "cpp": values["cpp"], "rust": values["rust"],
                     "rust_over_cpp": values["rust"]["seconds"] / values["cpp"]["seconds"]})
    cpp_times = [r["cpp"]["seconds"] for r in rows]
    rust_times = [r["rust"]["seconds"] for r in rows]
    ratios = [r["rust_over_cpp"] for r in rows]
    report = {
        "experiment": "RUST-02",
        "timestamp_utc": datetime.now(timezone.utc).isoformat(),
        "platform": platform.platform(),
        "machine": platform.machine(),
        "processor": platform.processor(),
        "logical_cpu_count": os.cpu_count(),
        "python": platform.python_version(),
        "iterations_per_trial": ITERATIONS,
        "trials": TRIALS,
        "warmup_iterations_per_implementation": 25_000,
        "cpp_median_seconds": statistics.median(cpp_times),
        "rust_median_seconds": statistics.median(rust_times),
        "median_paired_rust_over_cpp_ratio": statistics.median(ratios),
        "raw_trials": rows,
        "interpretation": "Hosted-runner microbenchmark only; no production speed claim. Compare within each OS, not across different runner types."
    }
    with open("cross-language-benchmark-results.json", "w", encoding="utf-8") as stream:
        json.dump(report, stream, indent=2)
        stream.write("\n")
    print(f"RUST-02: {TRIALS} paired trials x {ITERATIONS:,} iterations per implementation")
    print(f"C++ median:  {report['cpp_median_seconds']:.6f} s")
    print(f"Rust median: {report['rust_median_seconds']:.6f} s")
    print(f"Median paired Rust/C++ ratio: {report['median_paired_rust_over_cpp_ratio']:.3f}x")
    print("All paired workload checksums agree; raw measurements written to cross-language-benchmark-results.json.")
    print("Do not interpret hosted-runner timing as a general performance ranking.")

if __name__ == "__main__":
    main()
