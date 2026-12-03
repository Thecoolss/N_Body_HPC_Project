#include "nbody.h"

#include <math.h>
#include <omp.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Each unordered pair supplies one distance and two mass-weighted updates.
 * The caller supplies either the output arrays or a thread's private arrays. */
static inline void add_pairs(const Particles *p, int i, double *ax,
                             double *ay, double *az, double eps2)
{
    for (int j = i + 1; j < p->n; ++j) {
        double dx = p->x[j] - p->x[i];
        double dy = p->y[j] - p->y[i];
        double dz = p->z[j] - p->z[i];
        double r2 = dx*dx + dy*dy + dz*dz + eps2;
        double inv = 1.0 / (r2 * sqrt(r2));  /* project units: G = 1 */
        double si = p->mass[j] * inv, sj = p->mass[i] * inv;
        ax[i] += si * dx;
        ay[i] += si * dy;
        az[i] += si * dz;
        ax[j] -= sj * dx;
        ay[j] -= sj * dy;
        az[j] -= sj * dz;
    }
}

static void symmetric(Particles *p, int threaded)
{
    int n = p->n;
    double *ax = p->ax, *ay = p->ay, *az = p->az;
    memset(ax, 0, (size_t)n * sizeof(*ax));
    memset(ay, 0, (size_t)n * sizeof(*ay));
    memset(az, 0, (size_t)n * sizeof(*az));
    const double eps2 = 0.01 * 0.01;
    if (threaded) {
        /* Cyclic rows balance the triangular loop. Reduction includes the
         * private arrays and the cost of combining them at the end. */
#pragma omp parallel for schedule(static,1) reduction(+:ax[:n],ay[:n],az[:n])
        for (int i = 0; i < n; ++i)
            add_pairs(p, i, ax, ay, az, eps2);
    } else {
        for (int i = 0; i < n; ++i)
            add_pairs(p, i, ax, ay, az, eps2);
    }
}

static void evaluate(Particles *p, int use_symmetry, int threads)
{
    if (use_symmetry)
        symmetric(p, threads > 1);
    else if (threads > 1)
        compute_accelerations_openmp(p, 0, p->n, 1.0, 0.01);
    else
        compute_accelerations_serial(p, 0, p->n, 1.0, 0.01);
}

static int compare_case(int n, int calls, int threads)
{
    Particles p = {0}, ref = {0};
    int passed = 0;
    if (!particles_alloc(&p, n) || !particles_alloc(&ref, n) ||
        !particles_init_cube(&p, 42) || !particles_init_cube(&ref, 42))
        goto cleanup;
    compute_accelerations_serial(&ref, 0, n, 1.0, 0.01);
    for (int symmetric_mode = 0; symmetric_mode <= 1; ++symmetric_mode) {
        evaluate(&p, symmetric_mode, threads);
        const double *actual[] = {p.ax, p.ay, p.az};
        const double *expected[] = {ref.ax, ref.ay, ref.az};
        double max_error = 0;
        for (int k = 0; k < 3; ++k) {
            for (int i = 0; i < n; ++i) {
                double err = fabs(actual[k][i] - expected[k][i]);
                if (!isfinite(err) || err > 1e-10 + 1e-8 * fabs(expected[k][i])) {
                    fprintf(stderr, "FAIL n=%d i=%d axis=%d error=%g\n", n, i, k, err);
                    goto cleanup;
                }
                max_error = fmax(max_error, err);
            }
        }
        printf("check=PASS n=%d threads=%d symmetric=%d max_abs_error=%.9g\n",
               n, threads, symmetric_mode, max_error);
    }
    for (int rep = 0; calls && rep < 3; ++rep) {
        for (int order = 0; order < 2; ++order) {
            int mode = (rep + order) % 2;
            double start = omp_get_wtime();
            for (int j = 0; j < calls; ++j)
                evaluate(&p, mode, threads);
            printf("solver=%s n=%d threads=%d rep=%d calls=%d seconds_per_force=%.9g\n",
                   mode ? "symmetric" : "directed", n, threads, rep+1, calls,
                   (omp_get_wtime()-start)/calls);
        }
    }
    passed = 1;
cleanup:
    particles_free(&ref);
    particles_free(&p);
    return passed;
}

int main(void)
{
    int threads;
    omp_set_dynamic(0);
#pragma omp parallel
    {
#pragma omp single
        threads = omp_get_num_threads();
    }
    printf("seed=42 G=1 epsilon=0.01 threads=%d\n", threads);
    return compare_case(1, 0, threads) && compare_case(2, 0, threads) &&
           compare_case(1000, 10, threads) && compare_case(5000, 3, threads)
           ? EXIT_SUCCESS : EXIT_FAILURE;
}
