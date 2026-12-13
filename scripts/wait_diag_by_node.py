"""Split the NBODY_WAIT_DIAG per-rank times by node.

Slurm places ranks in blocks, so with R ranks on 2 nodes, ranks 0..R/2-1 run
on the first node of slurm_nodelist and the rest on the second.
For each split it prints, per node, the mean over that node's ranks of
barrier wait, force time and collective time (ms per step), then the median
over repetitions. Same force time on both nodes but different waits means the
waiting does not come from one node computing slower.

Usage: python3 scripts/wait_diag_by_node.py results/logs/hybrid_JOBID.out ...
"""
import sys
from collections import defaultdict
from statistics import mean, median


def parse_fields(line):
    return dict(item.split("=", 1) for item in line.split() if "=" in item)


def main():
    if len(sys.argv) < 2:
        print(__doc__)
        return 1

    # (job, node name, ranks, threads) -> {"wait": [...], "force": [...], ...}
    table = defaultdict(lambda: defaultdict(list))
    for path in sys.argv[1:]:
        node_names = []
        run = None
        with open(path, encoding="utf-8") as log:
            for line in log:
                if line.startswith("slurm_nodelist="):
                    node_names = line.strip().split("=", 1)[1].split(",")
                elif line.startswith("backend="):
                    fields = parse_fields(line)
                    timed = (fields["backend"].endswith("_waitdiag")
                             and "initial_energy" not in fields)
                    run = {"fields": fields, "ranks": []} if timed else None
                elif line.startswith("wait_diag") and run is not None:
                    run["ranks"].append(parse_fields(line))
                    if len(run["ranks"]) == int(run["fields"]["mpi_ranks"]):
                        add_run(table, run, node_names)
                        run = None

    print("| job | ranks | threads | node | wait | force | collective |")
    print("|---|---:|---:|---|---:|---:|---:|")
    for key in sorted(table, key=lambda k: (k[0], int(k[2]), k[1])):
        job, node, ranks, threads = key
        values = table[key]
        cells = [f"{median(values[name]):.1f}" if values[name] else "-"
                 for name in ("wait", "force", "collective")]
        print(f"| {job} | {ranks} | {threads} | {node} | " + " | ".join(cells)
              + " |")
    print("\nms per step, mean over the node's ranks, median over repetitions.")
    return 0


def add_run(table, run, node_names):
    fields = run["fields"]
    ranks = int(fields["mpi_ranks"])
    nodes = int(fields["nodes"])
    steps = int(fields["steps"])
    per_node = ranks // nodes
    for n in range(nodes):
        name = node_names[n] if n < len(node_names) else f"node{n}"
        mine = run["ranks"][n * per_node:(n + 1) * per_node]
        key = (fields["slurm_job_id"], name, fields["mpi_ranks"],
               fields["omp_threads"])
        for column, field in (("wait", "wait_seconds"),
                              ("force", "force_seconds"),
                              ("collective", "collective_seconds")):
            if field in mine[0]:
                # force_seconds also counts the initial force evaluation
                evals = steps + 1 if field == "force_seconds" else steps
                table[key][column].append(
                    mean(1000 * float(r[field]) / evals for r in mine))


if __name__ == "__main__":
    sys.exit(main())
