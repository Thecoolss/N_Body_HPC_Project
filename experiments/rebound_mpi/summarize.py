"""Rebuild the published MPI comparison from the three Slurm logs, from repo root."""
import csv
import shlex
from collections import defaultdict
from pathlib import Path
from statistics import median

import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt

logs = Path("results/logs")
cases = [
    (42047, 1, logs / "hybrid_42047.out"),
    (42019, 1, logs / "rebound_mpi_42019.out"),
    (42020, 2, logs / "rebound_mpi_42020.out"),
]
rows = []
for job, nodes, path in cases:
    times = defaultdict(list)
    errors = defaultdict(list)
    for line in path.read_text().splitlines():
        if line.startswith("backend=hybrid ") and "initial_energy=" not in line:
            data = dict(field.split("=", 1) for field in shlex.split(line))
            times[int(data["mpi_ranks"]), "direct"].append(float(data["seconds_per_step"]))
        elif line.startswith(("reference=direct n=5000 ", "solver=rebound_mpi_tree ")):
            data = dict(field.split("=", 1) for field in line.split())
            key = int(data["ranks"]), data["theta"]
            if "solver" in data:
                times[key].append(float(data["seconds_per_step"]))
            else:
                errors[key].append(float(data["relative_l2_error"]))
    ranks = (1, 2, 4, 8) if nodes == 1 else (2, 4, 8)
    modes = ("direct",) if job == 42047 else ("0.25", "0.5")
    for mode in modes:
        for rank in ranks:
            key = rank, mode
            if len(times[key]) != 3 or (mode != "direct" and len(errors[key]) != 3):
                raise ValueError(f"{path}: missing or extra samples for {key}")
            rows.append(dict(job=job, nodes=nodes, ranks=rank, n=5000, reps=3,
                             solver="hybrid" if mode == "direct" else "rebound_tree",
                             theta="" if mode == "direct" else mode,
                             initial_relative_l2=median(errors[key]) if errors[key] else "",
                             median_ms_per_step=1000 * median(times[key])))

with open("results/rebound_mpi_summary.csv", "w", newline="") as out:
    writer = csv.DictWriter(out, fieldnames=rows[0], lineterminator="\n")
    writer.writeheader()
    writer.writerows(rows)

fig, ax = plt.subplots(figsize=(7.4, 4.5), constrained_layout=True)
for job, theta, label, marker in [
    (42047, "", "Project direct MPI", "o"),
    (42019, "0.25", "REBOUND tree, θ = 0.25", "s"),
    (42019, "0.5", "REBOUND tree, θ = 0.5", "^"),
]:
    series = [r for r in rows if r["job"] == job and r["theta"] == theta]
    ax.plot([r["ranks"] for r in series], [r["median_ms_per_step"] for r in series],
            marker=marker, label=label)
ax.set(title="Direct and tree gravity on fortran · 5,000 particles",
       xlabel="MPI ranks (one core per rank)", ylabel="Median time per step (ms)")
ax.set_xscale("log", base=2)
ax.set_xticks([1, 2, 4, 8], ["1", "2", "4", "8"])
ax.set_ylim(bottom=0)
ax.grid(axis="y", alpha=0.25)
ax.legend()
fig.savefig("results/figures/rebound_mpi_vs_direct.png", dpi=180)
plt.close(fig)
