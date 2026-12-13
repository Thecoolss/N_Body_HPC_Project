# Gravitational N-body simulation

Direct all-pairs (`O(N^2)`) softened Newtonian N-body simulation in C11 with
kick-drift-kick leapfrog integration and Structure-of-Arrays storage, run on
the SciTech cluster through Slurm. All backends share the data layout,
initialization and output contract in [docs/INTERFACE.md](docs/INTERFACE.md)
and are checked against the serial reference.

| Program | Parallelism | Build |
|---|---|---|
| `nbody_serial` | none (reference) | `make` |
| `nbody_openmp` | OpenMP threads | `make` |
| `nbody_openmp_simd` | OpenMP threads, vectorized force kernel | `make` |
| `nbody_hybrid` | MPI ranks × OpenMP threads | `make` (or `make hybrid`) |
| `nbody_hybrid_simd` | MPI ranks × OpenMP threads, vectorized force kernel | `make` (or `make hybrid`) |
| `nbody_openacc` | one NVIDIA GPU (OpenACC) | `make openacc`, separate environment |

The `_simd` programs are the optimized versions. The scalar programs are kept
unchanged so the before/after comparison can be rerun.

## Build and test

Requirements: a C11 compiler, GNU Make, the C math library, Open MPI for the
hybrid programs, NVHPC for OpenACC, and Python 3 for the analysis scripts
(matplotlib for the figures).

```sh
. env/modules.sh   # on the cluster: OpenMPI/4.1.5-GCC-12.3.0
make               # the five CPU programs above
make test          # unit and CLI tests on one core (no MPI or GPU needed)
```

OpenACC uses its own environment, in a separate login shell:
`. env/modules_openacc.sh && make openacc`. `tests/test_hybrid.sh` and
`slurm/validate_hybrid.sbatch` check the MPI programs against serial inside a
Slurm allocation.

Flags: `-std=c11 -O2 -Wall -Wextra -Wpedantic -Wshadow -Wstrict-prototypes
-Werror`, plus `-fopenmp` for OpenMP and hybrid and `-fno-math-errno` for the
`_simd` programs. `make WERROR=` disables `-Werror`; `make OPTFLAGS=-O3` changes
the optimization level. Every binary embeds the Git commit, compiler and flags
it was built with. The login node has no AVX, so do not build with
`-march=native` there.

## Run

All programs take the same options:

```sh
./build/nbody_serial --n 1000 --steps 100 --dt 0.001 --eps 0.01 --seed 42 --check
```

| Option | Default | Meaning |
|---|---:|---|
| `--n` | 1000 | Number of particles; at least 1 |
| `--steps` | 100 | Number of KDK steps; at least 1 |
| `--dt` | 0.001 | Positive timestep |
| `--eps` | 0.01 | Positive Plummer softening |
| `--seed` | 42 | Unsigned 64-bit initialization seed |
| `--check` | off | Add initial/final energy and momentum |
| `--output FILE` | off | Write the final positions and velocities |

Threads come from `OMP_NUM_THREADS` and ranks from the MPI launcher, for
example `srun --mpi=pmix -n 4 ./build/nbody_hybrid --n 10000` inside an
allocation. The program prints one line of `key=value` fields (configuration,
layout, host, Slurm job ID, Git commit, build flags, timings). The timer covers
the initial force evaluation and all steps; initialization, diagnostics and
output are not timed. [docs/INTERFACE.md](docs/INTERFACE.md) defines every
field.

Compare two final states (for example serial against a parallel program):

```sh
./build/nbody_serial --n 1000 --output ref.txt
python3 scripts/compare_states.py ref.txt other.txt
```

## Experiments

Run significant workloads through Slurm, not on the login node. Each job
script in `slurm/` writes `results/logs/<name>_<jobid>.out` with job metadata
(host, CPU, modules, Git revision), one `--check` run and timed repetitions:

```sh
. env/modules.sh && make
sbatch slurm/serial.sbatch     # serial baseline
sbatch slurm/openmp.sbatch     # OpenMP thread scaling
sbatch slurm/hybrid.sbatch     # MPI ranks x OpenMP threads on 32 cores
```

[REPRODUCE.md](REPRODUCE.md) lists the exact command, node, commit and job ID
of every reported result, and the commands that rebuild every table and
figure in `results/` from the logs.

## Layout

- `include/`: shared headers (`nbody.h`, `config.h`, `report.h`).
- `src/`: shared modules, then `force_<backend>.c` and `main_<backend>.c` per
  backend.
- `tests/`: unit, CLI and OpenACC kernel tests.
- `env/`: cluster module environments (CPU and OpenACC).
- `slurm/`: job scripts for every experiment.
- `scripts/`: job metadata, state comparison, log-to-CSV, figures and MPI
  wait diagnosis.
- `experiments/`: REBOUND comparisons and the pair-symmetry kernel test.
- `results/`: job logs, CSV and Markdown summaries, figures.
- `docs/`: interface contract, OpenACC notes and the EuroHPC scale-up plan.
