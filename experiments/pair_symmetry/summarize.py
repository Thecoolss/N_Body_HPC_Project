"""Summarize SciTech job 42029. Run from the repository root."""
import csv
from collections import defaultdict
from pathlib import Path
from statistics import median

times = defaultdict(list)
checks = {}
for line in Path("results/logs/pair_symmetry_42029.out").read_text().splitlines():
    if line.startswith(("solver=", "check=")):
        row = dict(field.split("=", 1) for field in line.split())
        n, threads = int(row["n"]), int(row["threads"])
        if "check" in row:
            if row["check"] != "PASS":
                raise ValueError(f"Failed correctness check: {line}")
            checks[n, threads, int(row["symmetric"])] = float(row["max_abs_error"])
        else:
            times[n, threads, row["solver"]].append(float(row["seconds_per_force"]))

with open("results/pair_symmetry_summary.csv", "w", newline="") as out:
    writer = csv.writer(out, lineterminator="\n")
    writer.writerow(["job", "n", "threads", "reps", "directed_ms_per_force",
                     "symmetric_ms_per_force", "speedup", "symmetric_max_abs_error"])
    for n in (1000, 5000):
        for threads in (1, 32):
            directed = times[n, threads, "directed"]
            symmetric = times[n, threads, "symmetric"]
            if len(directed) != 3 or len(symmetric) != 3:
                raise ValueError(f"Expected three repetitions per kernel at N={n}, threads={threads}")
            a, b = median(directed), median(symmetric)
            writer.writerow([42029, n, threads, 3, f"{1000*a:.9g}", f"{1000*b:.9g}",
                             f"{a/b:.6f}", checks[n, threads, 1]])
