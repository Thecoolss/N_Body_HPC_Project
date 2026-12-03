#define _POSIX_C_SOURCE 200809L
#include "nbody.h"
#include "rebound.h"

#include <inttypes.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

static double now_seconds(void)
{
    struct timespec ts;
    if (clock_gettime(CLOCK_MONOTONIC, &ts) != 0) {
        perror("clock_gettime");
        exit(EXIT_FAILURE);
    }
    return (double)ts.tv_sec + 1e-9 * (double)ts.tv_nsec;
}

static int compare_case(int n, int timed_calls)
{
    const uint64_t seed = 42;
    const double G = 1.0, epsilon = 0.01;
    Particles p = {0};
    if (!particles_alloc(&p, n) || !particles_init_cube(&p, seed)) {
        particles_free(&p);
        return 0;
    }
    struct reb_simulation *r = reb_simulation_create();
    r->gravity = REB_GRAVITY_BASIC;
    r->G = G;
    r->softening = epsilon;
    for (int i = 0; i < n; ++i) {
        struct reb_particle body = {
            .m = p.mass[i], .x = p.x[i], .y = p.y[i], .z = p.z[i],
            .vx = p.vx[i], .vy = p.vy[i], .vz = p.vz[i]
        };
        reb_simulation_add(r, body);
    }

    compute_accelerations_serial(&p, 0, n, G, epsilon);
    reb_simulation_update_acceleration(r);
    double max_error = 0.0;
    int passed = 1;
    for (int i = 0; i < n; ++i) {
        const double project[] = {p.ax[i], p.ay[i], p.az[i]};
        const struct reb_particle *body = &r->particles[i];
        const double reference[] = {body->ax, body->ay, body->az};
        for (int k = 0; k < 3; ++k) {
            double error = fabs(project[k] - reference[k]);
            max_error = fmax(max_error, error);
            if (!isfinite(error) || error > 1e-10 + 1e-8 * fabs(reference[k])) {
                passed = 0;
            }
        }
    }
    printf("n=%d seed=%" PRIu64 " G=%g epsilon=%g max_abs_accel_error=%.9g status=%s\n",
           n, seed, G, epsilon, max_error, passed ? "PASS" : "FAIL");

    for (int rep = 0; passed && timed_calls > 0 && rep < 3; ++rep) {
        for (int order = 0; order < 2; ++order) {
            int use_rebound = (rep + order) % 2;
            double start = now_seconds();
            if (use_rebound) {
                for (int j = 0; j < timed_calls; ++j) {
                    reb_simulation_update_acceleration(r);
                }
            } else {
                for (int j = 0; j < timed_calls; ++j) {
                    compute_accelerations_serial(&p, 0, n, G, epsilon);
                }
            }
            double seconds = (now_seconds() - start) / timed_calls;
            printf("solver=%s n=%d rep=%d calls=%d seconds_per_force=%.9g\n",
                   use_rebound ? "rebound_basic" : "project_serial",
                   n, rep + 1, timed_calls, seconds);
        }
    }
    reb_simulation_free(r);
    particles_free(&p);
    return passed;
}

int main(void)
{
    printf("rebound_version=%s\n", reb_version_str);
    return compare_case(2, 0) && compare_case(1000, 10) && compare_case(5000, 3)
           ? EXIT_SUCCESS : EXIT_FAILURE;
}
