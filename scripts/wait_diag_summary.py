#!/usr/bin/env python3
"""Summarize the NBODY_WAIT_DIAG runs of the hybrid backend.

A diagnostic run prints its result line (backend=hybrid_waitdiag ...) and then
one "wait_diag rank=R ..." line per rank with that rank's totals over all
steps: time in the barrier before each exchange (wait: arrival imbalance) and
time in the exchange after the barrier (synchronized collective time). Check
runs (--check) are skipped, like in logs_to_csv.py.

For each ranks x threads layout it prints the median over repetitions of:
  wait mean / max      barrier time per step, averaged over ranks / worst rank
  collective mean/max  exchange time per step after the barrier
all in milliseconds per step.

Usage:
    python3 scripts/wait_diag_summary.py results/logs/hybrid_<job>.out ...
"""

import statistics
import sys
from collections import defaultdict


def parse_fields(line):
    """Turn 'key=value key=value' into a dict."""
    return dict(item.split("=", 1) for item in line.split() if "=" in item)


def read_runs(paths):
    """Return one dict per timed diagnostic run, with its per-rank lines."""
    runs = []
    for path in paths:
        current = None
        with open(path, encoding="utf-8") as log:
            for line in log:
                if line.startswith("backend="):
                    fields = parse_fields(line)
                    is_check = "initial_energy" in fields
                    is_diag = fields["backend"].endswith("_waitdiag")
                    current = None
                    if is_diag and not is_check:
                        current = {"fields": fields, "ranks": []}
                        runs.append(current)
                elif line.startswith("wait_diag") and current is not None:
                    current["ranks"].append(parse_fields(line))
    return runs


def per_step_ms(run, key):
    """Per-rank totals of `key`, converted to milliseconds per step."""
    steps = int(run["fields"]["steps"])
    return [1000 * float(r[key]) / steps for r in run["ranks"]]


def main():
    if len(sys.argv) < 2:
        print(__doc__)
        return 1

    groups = defaultdict(list)
    for run in read_runs(sys.argv[1:]):
        f = run["fields"]
        layout = (f["backend"], int(f["nodes"]), int(f["mpi_ranks"]),
                  int(f["omp_threads"]))
        wait = per_step_ms(run, "wait_seconds")
        coll = per_step_ms(run, "collective_seconds")
        step = 1000 * float(f["seconds_per_step"])
        groups[layout].append((statistics.mean(wait), max(wait),
                               statistics.mean(coll), max(coll), step,
                               f["slurm_job_id"]))

    print("| backend | nodes | ranks | threads | reps | wait mean | wait max "
          "| collective mean | collective max | step | job |")
    print("|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---|")
    for layout in sorted(groups):
        rows = groups[layout]
        medians = [statistics.median(row[i] for row in rows)
                   for i in range(5)]
        jobs = ",".join(sorted({row[5] for row in rows}))
        print(f"| {layout[0]} | {layout[1]} | {layout[2]} | {layout[3]} "
              f"| {len(rows)} | "
              + " | ".join(f"{value:.2f}" for value in medians)
              + f" | {jobs} |")
    print("\nAll times in ms per step, median over repetitions.")
    return 0


if __name__ == "__main__":
    sys.exit(main())
