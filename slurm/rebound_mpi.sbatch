#!/bin/bash -l
#SBATCH --job-name=rebound-tree
#SBATCH --output=results/logs/rebound_mpi_%j.out
#SBATCH --partition=cpu
#SBATCH --nodes=1
#SBATCH --ntasks-per-node=8
#SBATCH --cpus-per-task=1
#SBATCH --hint=nomultithread
#SBATCH --time=00:20:00
#SBATCH --mem=2G

cd "${SLURM_SUBMIT_DIR:?submit from the project root}"
. env/modules.sh
set -euo pipefail
: "${REBOUND_SRC:?export the path to the REBOUND 4.4.10 Git checkout}"
revision=3a1cbcbf2e4aaf3ac2ec37afcc4d08337bacb888
export OMP_NUM_THREADS=1
export OMPI_MCA_btl_tcp_if_include="${OMPI_MCA_btl_tcp_if_include:-10.205.20.0/24}"
export OMPI_MCA_pml="${OMPI_MCA_pml:-ob1}"
export OMPI_MCA_btl="${OMPI_MCA_btl:-self,vader,tcp}"
sh scripts/job_metadata.sh
mpicc --showme
printf 'rebound_commit=%s pml=%s btl=%s network=%s\n' "$revision" "$OMPI_MCA_pml" "$OMPI_MCA_btl" "$OMPI_MCA_btl_tcp_if_include"

# Executable and library must be visible to srun tasks on the second node.
mkdir -p build
workdir=$(mktemp -d "$SLURM_SUBMIT_DIR/build/rebound-mpi.XXXXXXXX")
trap 'rm -rf -- "$workdir"' EXIT
git -C "$REBOUND_SRC" archive "$revision" src | tar -x -C "$workdir"
set -x
make -C "$workdir/src" CC=mpicc MPI=1 OPENMP=0 SERVER=0 GITHASH="$revision" \
    OPT="-std=c99 -D_GNU_SOURCE -O2 -fPIC -Wno-unknown-pragmas -DGITHASH=$revision"
mpicc -O2 -std=c11 -DMPI -Iinclude -I"$workdir/src" \
    experiments/rebound_mpi/tree_scaling.c src/force_serial.c src/particles.c \
    -L"$workdir/src" -Wl,-rpath,"$workdir/src" -lrebound -lm -o "$workdir/tree_scaling"
for ranks in 1 2 4 8; do
    nodes=$SLURM_JOB_NUM_NODES
    if (( ranks % nodes != 0 || ranks > SLURM_NTASKS )); then continue; fi
    launch=(srun --mpi="${MPI_PLUGIN:-pmix}" --nodes="$nodes" -n "$ranks"
            --ntasks-per-node="$(( ranks / nodes ))" -c 1 --cpu-bind=cores --hint=nomultithread)
    "${launch[@]}" "$workdir/tree_scaling" exact
    for rep in 1 2 3; do
        echo "rep=$rep ranks=$ranks nodes=$nodes"
        for mode in tight loose; do
            "${launch[@]}" "$workdir/tree_scaling" "$mode"
        done
    done
done
