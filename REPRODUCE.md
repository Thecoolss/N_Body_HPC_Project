# Reproducing the experiments

## Environment

| Item | Value |
|---|---|
| Cluster | SciTech, nodes `haskell` and `fortran` (each 2 × AMD EPYC 9755) and `julia` (2 × AMD EPYC 9745); every node has 128 cores per socket, SMT 2, 512 logical CPUs and 2 NUMA nodes (CPU model as printed by `lscpu` in each job log). Partitions `cpu` (default), `gpu` and `interactive` all span the three nodes. Per-user limit 64 CPUs = 32 physical cores with `--hint=nomultithread`. Nodes are shared with other users' jobs |
| Modules | `env/modules.sh`: `OpenMPI/4.1.5-GCC-12.3.0` (loads `GCC/12.3.0`; `mpicc` wraps the same gcc 12.3.0) for serial, OpenMP and hybrid. `env/modules_openacc.sh`: `nvhpc/25.7` (`nvc`, CUDA 12.9) for OpenACC only |
| GPUs | haskell: 2 × RTX 6000 Ada (cc89); fortran: 2 × and julia: 1 × RTX PRO 6000 Blackwell (cc120). Request with `--partition=gpu --gres=gpu:1` |
| Login node | `rust`, a QEMU virtual CPU without AVX: do not build with `-march=native` or `-gpu=ccnative` there |
| Compiler flags | `-std=c11 -O2 -Wall -Wextra -Wpedantic -Wshadow -Wstrict-prototypes -Werror`, plus `-fopenmp` for OpenMP and hybrid. OpenACC: the same without `-Werror`, plus `-acc -gpu=cc89,cc120 -Minfo=accel`. Every binary prints its real flags in `build_flags` |
| MPI transport | Since `cf07216` (#10) `slurm/hybrid.sbatch` sets `OMPI_MCA_pml=ob1`, `OMPI_MCA_btl=self,vader,tcp` and `OMPI_MCA_btl_tcp_if_include=10.205.20.0/24`. Runs before that used Open MPI's default (UCX) |
| OpenMP placement | `OMP_PLACES=cores`, `OMP_PROC_BIND=close`, set in the job scripts and printed in each log's metadata |
| Seed | 42 (all randomness comes from `--seed`) |

Each binary prints its Git commit (`git describe --always --dirty`), compiler,
version and flags. Each job log also records host, CPU, modules and Slurm
allocation through `scripts/job_metadata.sh`.

## Build and test

```sh
git clone https://github.com/Thecoolss/N_Body_HPC_Project.git
cd N_Body_HPC_Project
git checkout <commit-or-tag>    # the reproducibility check below used 6a5502d
. env/modules.sh
make clean
make            # nbody_serial, nbody_openmp, nbody_openmp_simd, nbody_hybrid, nbody_hybrid_simd
make test       # unit + CLI tests; one core, no MPI or GPU needed
```

OpenACC (separate environment, run on a GPU node):

```sh
. env/modules_openacc.sh
make openacc    # build/nbody_openacc for cc89 and cc120
```

## Serial baseline

```sh
sbatch slurm/serial.sbatch
```

Command per run: `./build/nbody_serial --n 1000 --steps 100 --dt 0.001 --eps
0.01 --seed 42`, one `--check` run and three timed repetitions on one core
(`--ntasks=1 --cpus-per-task=1 --mem=1G`). The log is
`results/logs/serial_<jobid>.out`.

## Recorded runs

| Experiment | Commit | Job ID | Node | Modules | Log |
|---|---|---|---|---|---|
| Serial baseline N=1000, 100 steps | `0f39c80938b5` | 28010 | `haskell` | `GCC/12.3.0` | `results/logs/serial_28010.out` |

Serial baseline result (job 28010, 3 timed repetitions):

| Metric | Median | Range |
|---|---:|---|
| `seconds_per_step` | 3.0747e-3 s | 3.0696e-3 to 3.0751e-3 s (0.18%) |
| `interactions_per_second` | 3.249e8 | 3.249e8 to 3.255e8 |
| `elapsed_seconds` | 0.3105 s | 0.3100 to 0.3106 s |

The force kernel takes 99.9% of the elapsed time (`force_seconds` 0.3103 s of
0.3105 s). The `--check` run gives a relative energy change of -1.18e-8 over
100 steps, and momentum stays below 1.3e-18. Initial and final energies match
the local GCC 12.2.0 build bit for bit, so the result does not depend on that
machine or compiler version.

## Serial problem-size sweep

```sh
for n in 2000 5000 10000 20000; do
  sbatch --time=00:20:00 --export=ALL,N=$n slurm/serial.sbatch
done
sbatch --time=00:40:00 --export=ALL,N=100000,STEPS=10 slurm/serial.sbatch
```

All sweep binaries were built from `0f39c80938b5`. The job logs show
`git_head=6d94fd8`, a later commit that only added a log file, so the code is
identical. Collect the runs with (this regenerates both files exactly):

```sh
SERIAL_LOGS="results/logs/serial_28010.out results/logs/serial_28024.out \
    results/logs/serial_28025.out results/logs/serial_28026.out \
    results/logs/serial_28027.out results/logs/serial_28028.out"
python3 scripts/logs_to_csv.py $SERIAL_LOGS \
    --csv results/serial_runs.csv --summary results/serial_summary.md
```

List the six logs explicitly: `results/logs/serial_*.out` also matches
`serial_32283.out`, the rerun from the reproducibility check below, which is
not part of the baseline.

Medians of 3 timed repetitions (spread = (max − min) / median):

| N | steps | node | job | median s/step | spread | median interactions/s |
|---:|---:|---|---:|---:|---:|---:|
| 1,000 | 100 | haskell | 28010 | 3.0747e-3 | 0.2% | 3.249e8 |
| 2,000 | 100 | fortran | 28024 | 1.2246e-2 | 0.1% | 3.265e8 |
| 5,000 | 100 | fortran | 28025 | 7.6528e-2 | 1.3% | 3.266e8 |
| 10,000 | 100 | fortran | 28026 | 0.30634 | 5.1% | 3.264e8 |
| 20,000 | 100 | fortran | 28027 | 1.2244 | 0.1% | 3.267e8 |
| 100,000 | 10 | fortran | 28028 | 30.716 | 0.1% | 3.256e8 |

Findings:

- Time per step grows as N²: doubling N multiplies it by 3.997–4.003 (5k→10k,
  10k→20k). `interactions_per_second` stays within 0.4% of 3.26e8 from 2k to
  100k on `fortran`.
- No cache or memory effect appears up to N = 100,000. The four arrays the
  inner loop reads take 3.2 MB at that size, which fits in cache. The kernel is
  compute-bound, so its scalar arithmetic speed is the bottleneck (the SIMD
  optimization target).
- The two large spreads come from one slow repetition each: N = 10,000 rep 3
  is 5% slower and N = 5,000 rep 3 is 1.3% slower. The other repetitions agree
  within 0.1%. Report medians; the nodes are shared, so occasional
  interference is expected.
- `haskell` (N = 1,000) and `fortran` differ by 0.5% in interactions/s.
- The relative energy change over 100 steps stays below 1.2e-8 for every N,
  and every momentum component stays below 1.3e-18.

Local development checks used Debian GCC 12.2.0 (WSL). They are not reported
results.

## CPU scaling experiments (E2–E5)

Build on the login node with `. env/modules.sh && make`, then submit from the
repository root. Each job runs one `--check` run and three timed repetitions
per configuration inside one allocation, so every configuration of a job runs
on the same node(s).

| ID | Question | Command |
|---|---|---|
| E2 | OpenMP threads, N = 20,000, 20 steps | `sbatch slurm/openmp.sbatch` (defaults: `THREADS="1 2 4 8 16 32"`, 32 cores) |
| E3 | Pure MPI, N = 100,000, 10 steps | `sbatch --export=ALL,SPLITS="2x1 4x1 8x1 16x1 32x1" slurm/hybrid.sbatch` |
| E4 | Ranks × threads on 32 cores, one node | `sbatch slurm/hybrid.sbatch` (defaults: `SPLITS="1x32 2x16 4x8 8x4 16x2 32x1"`) |
| E5 | The E4 splits on two nodes, 16 + 16 cores | `sbatch --nodes=2 --ntasks-per-node=16 --export=ALL,SPLITS="2x16 4x8 8x4 16x2 32x1" slurm/hybrid.sbatch` |

Reported runs. "Binary" is the `git_commit` in each result line; `git_head`
is the checkout the job script ran from. E3–E5 ran after #10, so every log
shows `omp_proc_bind=close` and `mpi_pml=ob1`. E2 was not rerun: the OpenMP
code and `slurm/openmp.sbatch` settings did not change.

| ID | Job | Node(s) | Binary | `git_head` | Log |
|---|---:|---|---|---|---|
| E2 | 28604 | `haskell` | `19f3375be0f7` | `19f3375` | `results/logs/openmp_28604.out` |
| E3 | 28860 | `fortran` | `cf072160ebc9` | `5e44f5b` | `results/logs/hybrid_28860.out` |
| E4 | 28858 | `fortran` | `cf072160ebc9` | `cf07216` | `results/logs/hybrid_28858.out` |
| E5 | 28859 | `fortran`, `julia` | `cf072160ebc9` | `5e44f5b` | `results/logs/hybrid_28859.out` |

`5e44f5b` only adds a nodes column to `scripts/logs_to_csv.py`, so the job
script and binary are the same as `cf07216`. The E3 and E5 logs contain Open
MPI warnings `unlink(2) /dev/shm/vader_segment... No such file or directory`
at shutdown; they are harmless (the shared-memory files are already removed)
and the runs completed normally. E5 2×16 has an 8.2% spread, the noisiest row.

Superseded runs, kept as history and not used in the CSV:

| Job | Was | Why superseded |
|---:|---|---|
| 28605, 28607 | E4, E3 | Ran on UCX, before #10 |
| 28606 | E5 | Cancelled: Open MPI used the second network (10.205.10.0/24) between nodes; fixed in `5a30305` |
| 28660 | E5 | `omp_proc_bind=unset` (export bug in `5a30305`, fixed in #10) and UCX |

Collect the runs into the committed CSV and summary (this regenerates
`results/scaling_summary.md` exactly):

```sh
python3 scripts/logs_to_csv.py results/logs/openmp_28604.out \
    results/logs/hybrid_28858.out results/logs/hybrid_28859.out \
    results/logs/hybrid_28860.out \
    --csv results/scaling_runs.csv --summary results/scaling_summary.md
```

Speedups use the serial times above as the baseline (N = 20,000: job 28027;
N = 100,000: job 28028).

## Figures 1–3

Built from `results/scaling_runs.csv` and `results/serial_runs.csv`, so
regenerate those first if a log changes. On the login node (light work):

```sh
module load matplotlib/3.7.2-gfbf-2023a
python3 scripts/plot_results.py
```

| Figure | File | Data |
|---|---|---|
| 1 | `results/figures/fig1_openmp_scaling.png` | E2 (job 28604): speedup and efficiency over 1 thread |
| 2 | `results/figures/fig2_mpi_scaling.png` | E3 (job 28860): speedup over serial job 28028 (both on `fortran`) |
| 3 | `results/figures/fig3_splits_nodes.png` | E4 (28858) and E5 (28859): s/step per split, 1 and 2 nodes |

The matplotlib module uses the same GCC 12.3.0 toolchain as `env/modules.sh`.
Load it in a fresh shell or after `env/modules.sh`, not after
`env/modules_openacc.sh`.

## Pair-symmetry force benchmark

See the [experiment procedure, recorded timings and analysis commands](experiments/pair_symmetry/README.md).

## Optimization: SIMD force kernel (E8)

`nbody_openmp_simd` is the OpenMP backend with a vectorized force loop
(`src/force_openmp_simd.c`: no `j == i` branch, `omp simd` reduction) built
with `-fno-math-errno` (`SIMD_CFLAGS` in the Makefile). `make` builds it next to
the scalar `nbody_openmp`, so both versions stay reproducible. It is not in
`make test`. Both runs use the same node, workload and thread counts:

```sh
. env/modules.sh && make
sbatch --nodelist=haskell slurm/openmp.sbatch                  # scalar (before)
sbatch --nodelist=haskell --job-name=nbody-openmp-simd \
    --export=ALL,BINARY=build/nbody_openmp_simd slurm/openmp.sbatch   # SIMD (after)
python3 scripts/logs_to_csv.py results/logs/openmp_30413.out \
    results/logs/openmp_30410.out \
    --csv results/e8_runs.csv --summary results/e8_summary.md
```

The last command regenerates `results/e8_runs.csv` and `results/e8_summary.md`
exactly (checked). Figure 5 (`results/figures/fig5_simd.png`) comes from
`python3 scripts/plot_results.py`, which now also reads `results/e8_runs.csv`.

| Run | Job | Node | Binary | Log |
|---|---:|---|---|---|
| Scalar kernel (before) | 30413 | `haskell` | `b6fa5f6302e2` | `results/logs/openmp_30413.out` |
| SIMD kernel (after) | 30410 | `haskell` | `b6fa5f6302e2`, `-fno-math-errno` | `results/logs/openmp_30410.out` |

N = 20,000, 20 steps, median of 3. The SIMD kernel is 1.94× faster at 1 thread
(1.215 → 0.626 s/step) and 1.93× at 32 threads (0.0387 → 0.0200 s/step), close
to the 2 doubles per vector of a generic x86-64 build. It matches serial to
rounding (compare_states PASS); it is not bit-identical because the sums are
added in a different order. A `-march=znver4` build (8 doubles per vector,
AVX-512) was not measured; it would have to be built inside the job, because
the login node has no AVX.

Jobs 30410 and 30413 ran before `BINARY` existed in `slurm/openmp.sbatch`;
the commands above reproduce the same command lines (`command=` in each log).

## Hybrid backend with the SIMD kernel

`nbody_hybrid_simd` is `nbody_hybrid` with the E8 force kernel and
`-fno-math-errno`; `make` builds both. The hybrid scripts take the same
`BINARY` option. Validation, one node, and two nodes with a scalar baseline
from the same day:

```sh
. env/modules.sh && make
sbatch --nodelist=fortran,haskell --export=ALL,BINARY=build/nbody_hybrid_simd \
    slurm/validate_hybrid.sbatch
sbatch --nodelist=fortran --export=ALL,BINARY=build/nbody_hybrid_simd slurm/hybrid.sbatch
sbatch --nodes=2 --ntasks-per-node=16 --nodelist=fortran,haskell \
    --export=ALL,BINARY=build/nbody_hybrid_simd,SPLITS="2x16 4x8 8x4 16x2 32x1" \
    slurm/hybrid.sbatch
sbatch --nodes=2 --ntasks-per-node=16 --nodelist=fortran,haskell \
    --export=ALL,SPLITS="2x16 4x8 8x4 16x2 32x1" slurm/hybrid.sbatch
python3 scripts/logs_to_csv.py results/logs/hybrid_42356.out \
    results/logs/hybrid_42357.out results/logs/hybrid_42358.out
```

The last command prints the median table (no summary file is committed).

| Run | Job | Node(s) | Binary | Log |
|---|---:|---|---|---|
| Validation against serial, 1–16 ranks, 1–2 nodes | 42354 | `fortran`, `haskell` | `9814f98f253c` | `results/logs/validate_hybrid_42354.out` |
| SIMD, one node, 6 splits | 42356 | `fortran` | `9814f98f253c` | `results/logs/hybrid_42356.out` |
| SIMD, two nodes, 16 + 16 cores | 42357 | `fortran`, `haskell` | `9814f98f253c` | `results/logs/hybrid_42357.out` |
| Scalar, two nodes, 16 + 16 cores | 42358 | `fortran`, `haskell` | `9814f98f253c` | `results/logs/hybrid_42358.out` |

N = 100,000, 10 steps, median of 3. Validation: 13 of 13 runs PASS, largest
difference from serial 3.1e-16. One node: 0.505–0.516 s/step on every split,
1.94× (32×1) to 2.07× faster than the scalar E4 runs (job 28858). Two nodes:
0.600–0.691 s/step with SIMD and 1.136–1.359 s/step scalar.

## Hybrid correctness on the cluster

```sh
. env/modules.sh && make && sbatch slurm/validate_hybrid.sbatch
```

Job 28692 (`git_head` `3cf8754`, nodes `fortran` and `haskell`) compares
`nbody_hybrid` with `nbody_serial` through `scripts/compare_states.py`
(N = 1,000, 100 steps): 1, 2, 3, 4, 7 and 8 ranks on one node; 2, 3, 8 and 16
ranks on two nodes; and 2, 4 and 8 ranks × 2 threads on two nodes. All PASS. Log: `results/logs/validate_hybrid_28692.out`.

## Bottleneck analysis (E7)

Threads vs ranks on the same 32 cores. Pure OpenMP at N = 100,000, pinned to
`fortran` like E4:

```sh
. env/modules.sh && make
sbatch --nodelist=fortran --export=ALL,N=100000,STEPS=10,THREADS=32 slurm/openmp.sbatch
```

| Run | Job | Node | Binary | s/step (median of 3) |
|---|---:|---|---|---:|
| OpenMP, 1 × 32 threads | 29092 | `fortran` | `9dd27ddeb5ef` | 1.039 |
| Hybrid, 1 rank × 32 threads (E4) | 28858 | `fortran` | `cf072160ebc9` | 1.058 |
| Pure MPI, 32 ranks × 1 thread (E3/E4) | 28858, 28860 | `fortran` | `cf072160ebc9` | 0.979 |

Only the Makefile, `env/` and docs changed between `cf07216` and `9dd27dd`, not
the force code. Notes: `results/profiling/e7_threads_vs_ranks.md`.

Vectorization report of the force kernel (compile only, login node):

```sh
. env/modules.sh
gcc -std=c11 -O2 -fopenmp -Iinclude -fopt-info-vec-missed \
    -c src/force_openmp.c -o /dev/null 2> results/profiling/vectorization_O2.txt
```

The inner force loop is not vectorized ("control flow in loop" from the
`j == i` test; `sqrt` "clobbers memory" through `errno`). Output:
`results/profiling/vectorization_O2.txt`. GCC's internal temporary names (e.g.
`_96`) can differ between compiler versions; the messages do not.

## OpenACC and GPU vs CPU (E6)

One RTX 6000 Ada (`haskell`) against OpenMP on 32 cores of the same node, at
N = 1,000, 10,000, 20,000 and 100,000. Both scripts pin `haskell`, and the CPU
sweep uses `--hint=nomultithread` with `--cpus-per-task` passed to `srun`.

```sh
. env/modules.sh && make                  # nbody_serial (reference) and nbody_openmp
sbatch slurm/e6_openmp_sweep.sbatch       # CPU: 32 threads on haskell

# in a new login shell (see the nvhpc note below)
. env/modules_openacc.sh
sbatch slurm/e6_openacc_sweep.sbatch      # builds nbody_openacc on the GPU node

python3 scripts/plot_e6_crossover.py results/logs/e6_openacc_28906.out \
    results/logs/e6_openmp_29841.out $SERIAL_LOGS \
    --out results/e6_crossover
```

`$SERIAL_LOGS` is the list of six serial logs from the serial sweep above. The
last command regenerates `results/e6_crossover.csv` exactly (checked) and,
with `module load matplotlib/3.7.2-gfbf-2023a`, `results/e6_crossover.png`.

**Vectorized CPU against the GPU.** The same comparison with the SIMD kernel
(`nbody_openmp_simd`, see E8) on 32 cores of `haskell`. The script pins
`haskell` itself:

```sh
. env/modules.sh && make
sbatch slurm/e6_simd_sweep.sbatch         # SIMD CPU: 32 threads on haskell
python3 scripts/plot_e6_crossover.py results/logs/e6_openacc_28906.out \
    results/logs/e6_openmp_29841.out results/logs/e6_simd_41470.out \
    $SERIAL_LOGS --out results/e6_crossover_simd
```

The last command regenerates `results/e6_crossover_simd.csv` exactly (checked)
and, with matplotlib loaded, `results/e6_crossover_simd.png` (figure 4 of the
report).

| Run | Job | Node | Binary | Log |
|---|---:|---|---|---|
| SIMD CPU sweep | 41470 | `haskell`, 32 cores | `3d67b711cd95`, `-fno-math-errno` | `results/logs/e6_simd_41470.out` |

| Run | Job | Node / device | Binary | Log |
|---|---:|---|---|---|
| OpenACC sweep | 28906 | `haskell`, RTX 6000 Ada | `ff22609c62e5`, `-acc -gpu=cc89,cc120` | `results/logs/e6_openacc_28906.out` |
| OpenMP baseline | 29841 | `haskell`, 32 cores | `cb4ef1943553` | `results/logs/e6_openmp_29841.out` |

Job 29841's metadata shows `git_worktree=dirty`: a tracked file was modified
when the job ran, but the binary was built from clean `cb4ef19` (its
`git_commit` has no `-dirty` suffix). Its N = 20,000 time (0.0386 s/step)
matches E2 (0.0389 s/step, job 28604).

| N | GPU s/step | CPU scalar, 32 threads | Faster (scalar CPU) | CPU SIMD, 32 threads | Faster (SIMD CPU) |
|---:|---:|---:|---|---:|---|
| 1,000 | 0.000809 | 0.000118 | CPU, 6.9× | 0.0000681 | CPU, 11.9× |
| 10,000 | 0.00724 | 0.00970 | GPU, 1.3× | 0.00508 | CPU, 1.43× |
| 20,000 | 0.0275 | 0.0386 | GPU, 1.4× | 0.0201 | CPU, 1.37× |
| 100,000 | 0.407 | 1.022 | GPU, 2.5× | 0.515 | GPU, 1.27× |

All GPU runs pass the comparison with serial. The first single-N check, job
28623 (`results/logs/openacc_28623.out`, N = 1,000), also passed.

Run the OpenACC commands in their own login shell. `module purge` does not
undo nvhpc's `PATH` change, so `. env/modules.sh` afterwards in the same shell
links with `/usr/bin/ld` and the hybrid build fails with `undefined reference
to hwloc_...` (`env/modules.sh` warns about this).

## Two-node diagnosis: waiting, packed exchange and node speed

`nbody_hybrid` and `nbody_hybrid_simd` read two environment variables; the
defaults reproduce every other hybrid result in this file.

| Variable | Effect | `backend=` suffix |
|---|---|---|
| `NBODY_WAIT_DIAG=1` | `MPI_Barrier` before each exchange; prints one `wait_diag` line per rank with the barrier time (waiting for other ranks) and the exchange time after it. Diagnostic only | `_waitdiag` |
| `NBODY_EXCHANGE=packed` | x, y and z packed into one buffer and one `MPI_Allgatherv`, instead of three calls | `_packed` |

All runs: N = 100,000, 10 steps, 16 + 16 cores on two nodes or 32 cores on one.

**1 December, `fortran` + `julia`.** Validation of both exchange variants,
then the waiting diagnosis, then three gathers against packed (5 repetitions
each), then each node alone:

```sh
. env/modules.sh && make
SPLITS2="2x16 4x8 8x4 16x2 32x1"
sbatch --nodelist=fortran,julia slurm/validate_hybrid.sbatch
sbatch --nodelist=fortran,julia --export=ALL,NBODY_EXCHANGE=packed slurm/validate_hybrid.sbatch
sbatch --nodes=2 --ntasks-per-node=16 --nodelist=fortran,julia \
    --export=ALL,NBODY_WAIT_DIAG=1,SPLITS="$SPLITS2" slurm/hybrid.sbatch
sbatch --nodes=2 --ntasks-per-node=16 --nodelist=fortran,julia \
    --export=ALL,REPS=5,SPLITS="$SPLITS2" slurm/hybrid.sbatch
sbatch --nodes=2 --ntasks-per-node=16 --nodelist=fortran,julia \
    --export=ALL,NBODY_EXCHANGE=packed,REPS=5,SPLITS="$SPLITS2" slurm/hybrid.sbatch
sbatch --nodelist=fortran --export=ALL,SPLITS="32x1 2x16" slurm/hybrid.sbatch
sbatch --nodelist=julia --export=ALL,SPLITS="32x1 2x16" slurm/hybrid.sbatch
```

**12 December, `fortran` + `haskell`.** The waiting diagnosis with the scalar
and SIMD kernels, then each node alone:

```sh
SPLITS2="2x16 4x8 8x4 16x2 32x1"
sbatch --nodes=2 --ntasks-per-node=16 --nodelist=fortran,haskell \
    --export=ALL,NBODY_WAIT_DIAG=1,SPLITS="$SPLITS2" slurm/hybrid.sbatch
sbatch --nodes=2 --ntasks-per-node=16 --nodelist=fortran,haskell \
    --export=ALL,BINARY=build/nbody_hybrid_simd,NBODY_WAIT_DIAG=1,SPLITS="$SPLITS2" \
    slurm/hybrid.sbatch
sbatch --nodelist=fortran --export=ALL,SPLITS="2x16 32x1" slurm/hybrid.sbatch
sbatch --nodelist=haskell --export=ALL,SPLITS="2x16 32x1" slurm/hybrid.sbatch
```

Regenerate the committed summaries from the logs (each command below
reproduces its file exactly; checked):

```sh
L=results/logs
python3 scripts/logs_to_csv.py $L/hybrid_41440.out $L/hybrid_41441.out \
    --csv results/exchange_runs.csv --summary results/exchange_summary.md
python3 scripts/wait_diag_summary.py $L/hybrid_41439.out > results/wait_diag_summary.md
python3 scripts/wait_diag_summary.py $L/hybrid_45051.out $L/hybrid_45052.out \
    > results/wait_diag_summary_fortran_haskell.md
python3 scripts/wait_diag_by_node.py $L/hybrid_45051.out $L/hybrid_45052.out \
    > results/wait_diag_by_node_fortran_haskell.md
python3 scripts/logs_to_csv.py $L/hybrid_45053.out $L/hybrid_45054.out \
    --summary results/node_check_fortran_haskell.md
python3 scripts/logs_to_csv.py $L/hybrid_41444.out $L/hybrid_41445.out   # prints only
python3 scripts/wait_diag_by_node.py $L/hybrid_41439.out                 # prints only
```

| Run | Job | Node(s) | Binary | `git_head` | Log |
|---|---:|---|---|---|---|
| Validation, three gathers | 41437 | `fortran`, `julia` | `04edfb775fbc` | `04edfb7` | `results/logs/validate_hybrid_41437.out` |
| Validation, packed | 41438 | `fortran`, `julia` | `04edfb775fbc` | `04edfb7` | `results/logs/validate_hybrid_41438.out` |
| Waiting diagnosis, scalar | 41439 | `fortran`, `julia` | `04edfb775fbc` | `04edfb7` | `results/logs/hybrid_41439.out` |
| Three gathers, 5 reps | 41440 | `fortran`, `julia` | `04edfb775fbc` | `04edfb7` | `results/logs/hybrid_41440.out` |
| Packed, 5 reps | 41441 | `fortran`, `julia` | `04edfb775fbc` | `04edfb7` | `results/logs/hybrid_41441.out` |
| `fortran` alone | 41444 | `fortran` | `04edfb775fbc` | `aee3e20` | `results/logs/hybrid_41444.out` |
| `julia` alone | 41445 | `julia` | `04edfb775fbc` | `aee3e20` | `results/logs/hybrid_41445.out` |
| Waiting diagnosis, scalar | 45051 | `fortran`, `haskell` | `2bfbb0cd6811` | `2bfbb0c` | `results/logs/hybrid_45051.out` |
| Waiting diagnosis, SIMD | 45052 | `fortran`, `haskell` | `2bfbb0cd6811` | `2bfbb0c` | `results/logs/hybrid_45052.out` |
| `fortran` alone | 45053 | `fortran` | `2bfbb0cd6811` | `2bfbb0c` | `results/logs/hybrid_45053.out` |
| `haskell` alone | 45054 | `haskell` | `2bfbb0cd6811` | `2bfbb0c` | `results/logs/hybrid_45054.out` |

`aee3e20` only adds summary files to `04edfb7`, so the job script and binary
are the same.

Results:

- **Validation:** both exchange variants pass 13 of 13 comparisons with serial;
  packed is bit-identical to three gathers [41437, 41438].
- **Waiting against transfer:** after the barrier, the exchange takes 2–9 ms per
  step on `fortran` + `julia` [41439] and 1.3–5 ms on `fortran` + `haskell`,
  except 57–75 ms at 2×16 (one rank per node) [45051, 45052]. On 1 December
  ranks on `fortran` waited 97–167 ms per step for ranks on `julia`, and
  `julia` alone was 34% (2×16) and 47% (32×1) slower than `fortran` alone
  [41444, 41445]. On 12 December `fortran` and `haskell` alone agree within
  0.2% [45053, 45054].
- **Packed exchange:** −1.7% to +0.2% against three gathers, within the 0.7–3.7%
  spread between repetitions [41440, 41441].

## Reproducibility check (18 Nov 2026)

A fresh clone of `main` at `6a5502d` into an empty folder on `rust`, following
only this file:

1. **Build and test.** `. env/modules.sh && make && make test` built all four
   CPU binaries (serial, OpenMP, SIMD, hybrid) with `-Werror`; every test
   passed.
2. **Regenerate results from the committed logs.** Every command in this file
   reproduced the committed CSVs and summaries; figures 1, 2, 3 and 5 came out
   byte-identical with `matplotlib/3.7.2-gfbf-2023a`. Two differences, neither
   in the data: `results/serial_summary.md` predated the nodes column (now
   regenerated), and `results/e6_crossover.png` differs in bytes only (its CSV
   is identical).
3. **Rerun one experiment of each kind** through Slurm, from the same clone:

| Rerun | Repeats | Published | Rerun | Difference |
|---|---|---:|---:|---:|
| Serial N = 1,000 (job 32283) | 28010 | 0.003075 s/step | 0.003063 s/step | −0.4% |
| OpenMP 1 thread, N = 20,000 (32284) | E2, 28604 | 1.2150 s/step | 1.2223 s/step | +0.6% |
| OpenMP 32 threads (32284) | E2, 28604 | 0.03888 s/step | 0.03881 s/step | −0.2% |
| SIMD 1 thread (32285) | E8, 30410 | 0.6263 s/step | 0.6299 s/step | +0.6% |
| SIMD 32 threads (32285) | E8, 30410 | 0.02003 s/step | 0.02005 s/step | +0.1% |
| Hybrid validation, 1–16 ranks, 2 nodes (32286) | 28692 | all PASS | 27 PASS, 0 FAIL | same |
| OpenACC kernel tests and comparison (32287) | 28623 | all PASS | all PASS | same |

All timings are within 1% of the published values and every result line
records `git_commit=...-g6a5502d0cc27`. The SIMD speedup reproduces (1.94× at
1 thread, 1.94× at 32). The OpenACC rerun ran on `fortran` (RTX PRO 6000
Blackwell, cc120) while the original ran on `haskell` (Ada, cc89), so both GPU
targets of the build are checked. Logs: `results/logs/*_3228[3-7].out`.


## REBOUND MPI tree scaling and direct MPI comparison

See the [experiment procedure, recorded timings and analysis commands](experiments/rebound_mpi/README.md).

## REBOUND reference comparison (one CPU core)

From the repository root on SciTech, put REBOUND's pinned source in a
compute-node-visible directory. The job builds both solvers with the same C
compiler at `-O2`. OpenMP is disabled in REBOUND.

```sh
git clone --branch 4.4.10 --depth 1 https://github.com/hannorein/rebound.git ../rebound-4.4.10
export REBOUND_SRC="$(cd ../rebound-4.4.10 && pwd)"
sbatch --export=ALL slurm/rebound.sbatch
```

The job writes `results/logs/rebound_<jobid>.out`. Both kernels receive the
same seeded particles in memory, with G=1 and epsilon=0.01. Check for PASS
at N=2, 1000, and 5000. Each component must agree to within
`1e-10 + 1e-8 * abs(reference)`. For N=1000 and 5000, report the median
of the three seconds_per_force values per solver. Each repetition averages
multiple evaluations on fixed positions after a correctness run. Initialization,
integration, and state comparison are outside the timer. REBOUND 4.4.10's
single-threaded basic gravity solver uses each unordered pair once. The
project's original serial kernel evaluates both directions.

[Job 41510](results/logs/rebound_41510.out) ran on one physical core of
`haskell` with GCC 12.3.0 and REBOUND 4.4.10. The log records project base
`28aa529`. All three acceleration checks passed, with exact agreement for
the two-particle case.

| Particles | Project serial (ms/force) | REBOUND basic (ms/force) | Project time / REBOUND time | Max absolute acceleration difference |
|---:|---:|---:|---:|---:|
| 1,000 | 3.081 | 2.055 | 1.499× | 8.88e-16 |
| 5,000 | 77.029 | 51.444 | 1.497× | 6.66e-16 |

REBOUND used about one-third less time per force evaluation at both sizes.
The ratio measures the combined differences between these two implementations.
