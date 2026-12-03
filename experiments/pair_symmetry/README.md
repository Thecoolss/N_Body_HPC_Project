# Pair symmetry on one and 32 cores

From the repository root on SciTech, submit `sbatch slurm/pair_symmetry.sbatch`.
The job checks every acceleration component against the original serial kernel
on identical seeded particles (including an unequal-mass two-body case).
It times repeated force evaluations on fixed positions at N=1000 and 5000,
using the same sizes and units as REBOUND reference job 41510.

For each N and thread count, report the median of the three seconds_per_force
values for each solver and divide directed time by symmetric time. At one core
both kernels are serial. At 32 cores the baseline owns whole targets, while the
symmetric kernel uses a private acceleration array per coordinate per thread
and reduces the contributions. Initialization of partial sums and the reduction
are inside the timer. Thread-private storage costs about 24 × N bytes per
thread. Attribute the measured speedup to the whole kernel. Do not equate half
as many pair distances with half the elapsed time.

## SciTech results

[Job 42029](../../results/logs/pair_symmetry_42029.out) ran on julia (AMD EPYC
9745, GCC 12.3.0). Both kernels passed all 16 componentwise check cases
across the two thread counts and four sizes. The maximum absolute difference
from the serial reference was 4.0 × 10⁻¹⁵.

| Particles | Threads | Directed ms/force | Symmetric ms/force | Directed / symmetric |
|---:|---:|---:|---:|---:|
| 1,000 | 1 | 3.437 | 2.296 | 1.497× |
| 1,000 | 32 | 0.141 | 0.136 | 1.036× |
| 5,000 | 1 | 85.556 | 57.233 | 1.495× |
| 5,000 | 32 | 3.284 | 2.206 | 1.489× |

Pair symmetry saved roughly one-third of serial force time at both sizes.
At 32 threads the saving grew from 3.5% at 1,000 particles to 32.8% at
5,000. The result is consistent with the fixed thread count and the private
array reduction becoming cheaper relative to the quadratic force loop.
Only whole-kernel durations were measured. Prior REBOUND reference job
41510 used haskell, so compare the kernels within this job for the effect
of symmetry.

Regenerate the [CSV](../../results/pair_symmetry_summary.csv) from the root:

```sh
python3 experiments/pair_symmetry/summarize.py
```
