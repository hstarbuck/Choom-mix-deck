#!/usr/bin/env python3
"""Paired release-mode benchmarks split by CHOOM AutoMix primitive."""
import json
import math
import os
import platform
import statistics
import subprocess
import sys
from datetime import datetime, timezone

MODES = ["nextbar", "tempo", "timing", "handoff", "envelope", "window"]
ITERATIONS = 5_000_000
TRIALS = 7

def execute(binary, mode, iterations):
    result = subprocess.run([binary, "--bench", mode, str(iterations)], text=True,
                            capture_output=True, check=False)
    if result.returncode:
        raise RuntimeError(f"{binary} ({mode}) exited {result.returncode}: {result.stderr}")
    fields = result.stdout.strip().split()
    if len(fields) != 5 or fields[0] != "BENCH" or fields[1] != mode:
        raise RuntimeError(f"unexpected benchmark output from {binary}: {result.stdout!r}")
    count, seconds, checksum = int(fields[2]), float(fields[3]), float(fields[4])
    if count != iterations or not math.isfinite(seconds) or seconds <= 0 or not math.isfinite(checksum):
        raise RuntimeError(f"invalid benchmark result from {binary}: {result.stdout!r}")
    return {"seconds": seconds, "checksum": checksum}

def main():
    if len(sys.argv) != 3:
        raise SystemExit("usage: benchmark.py CPP_REFERENCE RUST_CANDIDATE")
    cpp_exe, rust_exe = sys.argv[1:3]
    report_modes = {}
    for mode in MODES:
        execute(cpp_exe, mode, 25_000)
        execute(rust_exe, mode, 25_000)
        rows = []
        for trial in range(TRIALS):
            order = [("cpp", cpp_exe), ("rust", rust_exe)]
            if trial % 2:
                order.reverse()
            values = {}
            for name, binary in order:
                values[name] = execute(binary, mode, ITERATIONS)
            if not math.isclose(values["cpp"]["checksum"], values["rust"]["checksum"],
                                rel_tol=1e-10, abs_tol=1e-10):
                raise RuntimeError(f"{mode} checksum mismatch on trial {trial}: {values}")
            rows.append({"trial": trial + 1, "cpp": values["cpp"], "rust": values["rust"],
                         "rust_over_cpp": values["rust"]["seconds"] / values["cpp"]["seconds"]})
        cpp_times = [r["cpp"]["seconds"] for r in rows]
        rust_times = [r["rust"]["seconds"] for r in rows]
        ratios = [r["rust_over_cpp"] for r in rows]
        report_modes[mode] = {
            "cpp_median_seconds": statistics.median(cpp_times),
            "rust_median_seconds": statistics.median(rust_times),
            "median_paired_rust_over_cpp_ratio": statistics.median(ratios),
            "raw_trials": rows
        }
        print(f"{mode:9s} C++ {statistics.median(cpp_times):.6f}s | Rust {statistics.median(rust_times):.6f}s | Rust/C++ {statistics.median(ratios):.3f}x")
    report = {
        "experiment": "RUST-03",
        "timestamp_utc": datetime.now(timezone.utc).isoformat(),
        "platform": platform.platform(),
        "machine": platform.machine(),
        "processor": platform.processor(),
        "logical_cpu_count": os.cpu_count(),
        "python": platform.python_version(),
        "iterations_per_trial": ITERATIONS,
        "trials_per_mode": TRIALS,
        "warmup_iterations_per_implementation_per_mode": 25_000,
        "modes": report_modes,
        "interpretation": "Hosted-runner per-primitive screening microbenchmark only. Compare within each OS; no production speed claim."
    }
    with open("cross-language-benchmark-results.json", "w", encoding="utf-8") as stream:
        json.dump(report, stream, indent=2)
        stream.write("\n")
    print("All paired checksums agree. Raw measurements written to cross-language-benchmark-results.json.")

if __name__ == "__main__":
    main()
