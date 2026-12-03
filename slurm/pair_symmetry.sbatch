#!/bin/bash -l
#SBATCH --job-name=pair-symmetry
#SBATCH --output=results/logs/pair_symmetry_%j.out
#SBATCH --partition=cpu
#SBATCH --nodes=1
#SBATCH --ntasks=1
#SBATCH --cpus-per-task=32
#SBATCH --hint=nomultithread
#SBATCH --time=00:10:00
#SBATCH --mem=2G

cd "${SLURM_SUBMIT_DIR:?submit from the project root}"
. env/modules.sh
set -euo pipefail
export OMP_PLACES=cores OMP_PROC_BIND=close OMP_DYNAMIC=false
sh scripts/job_metadata.sh
workdir=$(mktemp -d)
trap 'rm -rf -- "$workdir"' EXIT
set -x
"${CC:-cc}" -std=c11 -O2 -Wall -Wextra -fopenmp -Iinclude \
    experiments/pair_symmetry/compare.c src/particles.c src/force_serial.c \
    src/force_openmp.c -lm -o "$workdir/compare"
for threads in 1 32; do
    OMP_NUM_THREADS=$threads srun -n 1 -c "$threads" --cpu-bind=cores \
        --hint=nomultithread "$workdir/compare"
done
