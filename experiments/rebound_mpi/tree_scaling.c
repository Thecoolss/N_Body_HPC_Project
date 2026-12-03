#include "nbody.h"
#include "rebound.h"

#include <math.h>
#include <mpi.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* All initial velocities are zero. REBOUND's first half-drift therefore
 * leaves positions unchanged; acceleration after that step is the initial
 * force, even though its final half-drift has moved the particles. */
static void check_initial_force(struct reb_simulation *r, Particles *ref, double theta)
{
    int *owners = calloc((size_t)ref->n, sizeof(*owners));
    if (!owners)
        MPI_Abort(MPI_COMM_WORLD, 1);
    double sums[2] = {0}, max_error = 0;
    for (unsigned int j = 0; j < r->N; ++j) {
        const struct reb_particle *b = &r->particles[j];
        if (b->hash >= (unsigned int)ref->n)
            MPI_Abort(MPI_COMM_WORLD, 1);
        int i = (int)b->hash;
        ++owners[i];
        compute_accelerations_serial(ref, i, i+1, r->G, r->softening);
        const double a[] = {b->ax, b->ay, b->az};
        const double exact[] = {ref->ax[i], ref->ay[i], ref->az[i]};
        for (int k = 0; k < 3; ++k) {
            double e = a[k] - exact[k];
            if (!isfinite(e) || (theta == 0 && fabs(e) > 1e-10 + 1e-8*fabs(exact[k]))) {
                fprintf(stderr, "Invalid acceleration: rank=%d particle=%d axis=%d error=%g\n",
                        r->mpi_id, i, k, e);
                MPI_Abort(MPI_COMM_WORLD, 1);
            }
            sums[0] += e*e;
            sums[1] += exact[k]*exact[k];
            max_error = fmax(max_error, fabs(e));
        }
    }
    MPI_Allreduce(MPI_IN_PLACE, owners, ref->n, MPI_INT, MPI_SUM, MPI_COMM_WORLD);
    for (int i = 0; i < ref->n; ++i) {
        if (owners[i] != 1) {
            fprintf(stderr, "Invalid particle ownership for id=%d\n", i);
            MPI_Abort(MPI_COMM_WORLD, 1);
        }
    }
    free(owners);
    MPI_Allreduce(MPI_IN_PLACE, sums, 2, MPI_DOUBLE, MPI_SUM, MPI_COMM_WORLD);
    MPI_Allreduce(MPI_IN_PLACE, &max_error, 1, MPI_DOUBLE, MPI_MAX, MPI_COMM_WORLD);
    if (r->mpi_id == 0)
        printf("reference=direct n=%d ranks=%d theta=%g relative_l2_error=%.9g max_abs_error=%.9g\n",
               ref->n, r->mpi_num, theta, sqrt(sums[0]/sums[1]), max_error);
}

int main(int argc, char **argv)
{
    if (argc != 2 || (strcmp(argv[1], "exact") && strcmp(argv[1], "tight") && strcmp(argv[1], "loose"))) {
        fprintf(stderr, "Usage: tree_scaling exact|tight|loose\n");
        return EXIT_FAILURE;
    }
    int control = strcmp(argv[1], "exact") == 0;
    int n = control ? 1000 : 5000;
    double theta = control ? 0.0 : (strcmp(argv[1], "tight") == 0 ? 0.25 : 0.5);
    struct reb_simulation *r = reb_simulation_create();
    r->integrator = REB_INTEGRATOR_LEAPFROG;
    r->gravity = REB_GRAVITY_TREE;
    r->boundary = REB_BOUNDARY_OPEN;
    r->G = 1;
    r->softening = 0.01;
    r->dt = 0.001;
    r->opening_angle2 = theta * theta;
    reb_simulation_configure_box(r, 1.25, 2, 2, 2);
    reb_mpi_init(r);

    Particles ref = {0};
    if (!particles_alloc(&ref, n) || !particles_init_cube(&ref, 42))
        MPI_Abort(MPI_COMM_WORLD, 1);
    if (r->mpi_id == 0) {
        for (int i = 0; i < n; ++i) {
            struct reb_particle b = {.hash = (uint32_t)i, .m = ref.mass[i],
                .x = ref.x[i], .y = ref.y[i], .z = ref.z[i]};
            reb_simulation_add(r, b);
        }
    }
    reb_simulation_step(r);
    check_initial_force(r, &ref, theta);
    particles_free(&ref);

    if (!control) {
        const int steps = 10;
        MPI_Barrier(MPI_COMM_WORLD);
        double start = MPI_Wtime();
        for (int step = 0; step < steps; ++step)
            reb_simulation_step(r);
        double duration = MPI_Wtime() - start;
        MPI_Allreduce(MPI_IN_PLACE, &duration, 1, MPI_DOUBLE, MPI_MAX, MPI_COMM_WORLD);
        unsigned int total = r->N;
        MPI_Allreduce(MPI_IN_PLACE, &total, 1, MPI_UNSIGNED, MPI_SUM, MPI_COMM_WORLD);
        if (total != (unsigned int)n)
            MPI_Abort(MPI_COMM_WORLD, 1);
        if (r->mpi_id == 0)
            printf("solver=rebound_mpi_tree version=%s n=%d ranks=%d theta=%g steps=%d seconds_per_step=%.9g\n",
                   reb_version_str, n, r->mpi_num, theta, steps, duration/steps);
    }
    reb_mpi_finalize(r);
    reb_simulation_free(r);
    return EXIT_SUCCESS;
}
