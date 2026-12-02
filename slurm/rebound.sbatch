#!/bin/bash -l
#SBATCH --job-name=nbody-rebound
#SBATCH --output=results/logs/rebound_%j.out
#SBATCH --time=00:10:00
#SBATCH --nodes=1
#SBATCH --ntasks=1
#SBATCH --cpus-per-task=1
#SBATCH --hint=nomultithread
#SBATCH --mem=1G

cd "${SLURM_SUBMIT_DIR:?submit from the project root}"
. env/modules.sh
set -euo pipefail
export OMP_NUM_THREADS=1
sh scripts/job_metadata.sh

# The checkout must be visible from the compute node. Build from the pinned
# commit in job-local storage so concurrent jobs cannot share stale objects.
: "${REBOUND_SRC:?set REBOUND_SRC to the REBOUND 4.4.10 Git checkout}"
revision=3a1cbcbf2e4aaf3ac2ec37afcc4d08337bacb888
workdir=$(mktemp -d "${TMPDIR:-/tmp}/nbody-rebound.XXXXXXXX")
trap 'rm -rf -- "$workdir"' EXIT
git -C "$REBOUND_SRC" archive "$revision" src | tar -x -C "$workdir"
compiler=${CC:-cc}
printf 'rebound_commit=%s\n' "$revision"
set -x
make -C "$workdir/src" CC="$compiler" SERVER=0 OPENMP=0 MPI=0 GITHASH="$revision" \
    OPT='-std=c99 -D_GNU_SOURCE -O2 -fPIC -Wno-unknown-pragmas'
"$compiler" -std=c11 -O2 -Iinclude -I"$workdir/src" experiments/rebound/compare_forces.c \
    src/particles.c src/force_serial.c -L"$workdir/src" -Wl,-rpath,"$workdir/src" \
    -lrebound -lm -o "$workdir/compare_forces"
srun --cpu-bind=cores "$workdir/compare_forces"
