# REBOUND MPI tree accuracy and strong scaling

From the repository root on SciTech, reuse the REBOUND checkout from job 41510
or clone it once, then submit the following from the same directory.

```bash
git clone --branch 4.4.10 --depth 1 https://github.com/hannorein/rebound.git ../rebound-4.4.10
export REBOUND_SRC="$(cd ../rebound-4.4.10 && pwd)"
sbatch --nodelist=fortran --export=ALL slurm/rebound_mpi.sbatch
sbatch --nodes=2 --ntasks-per-node=4 --nodelist=fortran,haskell --export=ALL slurm/rebound_mpi.sbatch
```

The job builds REBOUND 4.4.10 with MPI and leapfrog and uses eight spatial
root boxes (2 × 2 × 2), supporting 1, 2, 4 and 8 ranks. After initialization
at rank 0, REBOUND handles particle distribution, tree construction and
exchange of essential tree cells. Each process owns part of the domain.

The exact control uses 1,000 particles and opening angle zero. Every leaf
must be visited and every acceleration component must match the direct
project reference within 1e-10 + 1e-8 × |reference|. For N=5,000, compare
opening angles 0.25 and 0.5. Both use the same positions and normalized
masses, seed 42, G=1, epsilon=0.01, and dt=0.001. After the first untimed
step we verify unique ownership of each particle ID and report the maximum
component error and relative L2 error against direct gravity. The latter is
sqrt(sum of squared component errors / sum of squared reference components).
The first half-drift of these initially stationary particles preserves the
positions at which the reference is evaluated.

Report the median of three fresh runs for each angle, rank count and node
count. Each run times ten evolving steps after the initial check, taking the
maximum elapsed time across ranks. Record node lists and job IDs. Use the
one-rank time for the same angle as the strong-scaling baseline. Compare
one and two nodes at equal total ranks. Report error alongside timing;
these are full approximate tree steps, while job 41510 measured fixed-position
direct force evaluations. The exact control and serial reference are untimed.

## Compare against the project MPI solver

To reproduce [job 42047](../../results/logs/hybrid_42047.out), load the CPU
environment and build the default scalar hybrid binary. One thread per rank
makes this a pure-MPI layout. The job uses the original three position gathers.

```bash
. env/modules.sh
make hybrid
export N=5000 STEPS=10 SEED=42 DT=0.001 EPS=0.01 REPS=3
export SPLITS="1x1 2x1 4x1 8x1" NBODY_EXCHANGE=three NBODY_WAIT_DIAG=0
sbatch --nodes=1 --ntasks-per-node=8 --nodelist=fortran --export=ALL slurm/hybrid.sbatch
```

All three jobs record project base `28aa529`. [42019](../../results/logs/rebound_mpi_42019.out)
and 42047 ran on fortran. [42020](../../results/logs/rebound_mpi_42020.out)
split the ranks evenly across fortran and haskell. Times are medians of
three ten-step runs, in milliseconds per step. The direct medians exclude
the separate check run. The two-node columns contain tree timings only.

| Total ranks | Direct, one node | Tree θ=0.25, one node | Tree θ=0.5, one node | Tree θ=0.25, two nodes | Tree θ=0.5, two nodes |
|---:|---:|---:|---:|---:|---:|
| 1 | 87.68 | 73.32 | 21.81 | — | — |
| 2 | 43.97 | 34.18 | 10.10 | 34.23 | 10.75 |
| 4 | 22.19 | 15.49 | 4.72 | 16.52 | 5.21 |
| 8 | 11.24 | 7.62 | 2.42 | 8.83 | 2.94 |

On eight cores of fortran, the direct/tree time ratio was 1.47 at θ=0.25 and 4.64 at θ=0.5. The corresponding
initial relative L2 force errors were 0.054% and 0.501%. The fully opened
1,000-particle control agreed within 2.89 × 10⁻¹⁵ in every configuration.
The project's direct one-to-eight-rank speedup was 7.80×. At eight ranks,
moving the tree run to two nodes increased step time by 15.8% and 21.4% for
the tighter and looser angles, respectively.

These comparisons measure application step time. The project uses direct
gravity and kick–drift–kick and times steps 1–10 after the initial force.
REBOUND uses approximate tree gravity and drift–kick–drift and times steps
2–11 after one untimed step. Force errors refer to the initial particle
positions. Separate jobs used the same host for the one-node comparison.

Regenerate the [summary CSV](../../results/rebound_mpi_summary.csv) and
[one-node scaling figure](../../results/figures/rebound_mpi_vs_direct.png)
from the root:

```bash
module load matplotlib/3.7.2-gfbf-2023a
python3 experiments/rebound_mpi/summarize.py
```
