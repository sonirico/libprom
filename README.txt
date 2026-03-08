libprom
=======

Minimal, lock-free Prometheus client library for C17.

  https://prometheus.io

Features:

  - Zero external dependencies for the core (counter, gauge, histogram, render)
  - Lock-free via C17 _Atomic -- safe to instrument from any thread
  - Optional HTTP /metrics server via libmicrohttpd (-DPROM_ENABLE_HTTP=ON)
  - Single-header API (prom.h) -- embeddable via CMake FetchContent
  - Prometheus text exposition format 0.0.4


QUICK START
-----------

    #include "prom.h"

    prom_registry *r = prom_registry_new();

    prom_metric *requests = prom_counter_new(r,
        "http_requests_total", "Total HTTP requests.",
        2, (const char *[]){"method", "status"});

    prom_metric *latency = prom_histogram_new(r,
        "request_duration_seconds", "Request latency.",
        1, (const char *[]){"handler"},
        9, (const double[]){0.005, 0.01, 0.025, 0.05, 0.1, 0.25, 0.5, 1.0, 2.5});

    /* In your hot path */
    prom_counter_inc(requests, (const char *[]){"GET", "200"});

    struct timespec t0 = prom_now();
    /* ... do work ... */
    prom_histogram_observe(latency, (const char *[]){"/api"}, prom_elapsed_s(t0));

    /* Render to text */
    char buf[8192];
    prom_registry_render(r, buf, sizeof(buf));
    fputs(buf, stdout);

    /* Optional: HTTP /metrics on port 9090 */
    prom_http_start(r, 9090);   /* requires -DPROM_ENABLE_HTTP */

    prom_registry_free(r);


FILES
-----

    prom.h          Public API header
    prom.c          Core implementation (no external deps)
    prom_http.c     Optional HTTP server (requires libmicrohttpd)
    CMakeLists.txt  Build system
    examples/       Usage examples
    tests/          Unit tests


API
---

Registry:

    prom_registry *prom_registry_new(void);
    void           prom_registry_free(prom_registry *r);

Metric constructors (return NULL on error):

    prom_metric *prom_counter_new(prom_registry *r,
                                  const char *name, const char *help,
                                  int nlabels, const char *const *label_names);

    prom_metric *prom_gauge_new(prom_registry *r,
                                const char *name, const char *help,
                                int nlabels, const char *label_names);

    prom_metric *prom_histogram_new(prom_registry *r,
                                    const char *name, const char *help,
                                    int nlabels, const char *const *label_names,
                                    int nbuckets, const double *bounds);

    Pass nlabels=0 and label_names=NULL for metrics with no labels.

Counter:

    void prom_counter_inc(prom_metric *m, const char *const *label_values);
    void prom_counter_add(prom_metric *m, const char *const *label_values, int64_t v);

Gauge:

    void prom_gauge_set(prom_metric *m, const char *const *label_values, double v);
    void prom_gauge_inc(prom_metric *m, const char *const *label_values);
    void prom_gauge_dec(prom_metric *m, const char *const *label_values);

Histogram:

    void prom_histogram_observe(prom_metric *m, const char *const *label_values, double v);

Timing helpers:

    struct timespec prom_now(void);               /* CLOCK_MONOTONIC */
    double          prom_elapsed_s(struct timespec start);

Render:

    int prom_registry_render(prom_registry *r, char *buf, size_t cap);

    Writes Prometheus exposition text into buf[0..cap-1].
    Returns bytes written (excluding NUL). Thread-safe.

HTTP server (requires -DPROM_ENABLE_HTTP and libmicrohttpd):

    int  prom_http_start(prom_registry *r, int port);
    void prom_http_stop(void);


BUILD
-----

Standalone:

    cmake -B build -DPROM_ENABLE_HTTP=ON
    cmake --build build
    ctest --test-dir build

Core only (no libmicrohttpd required):

    cmake -B build -DPROM_ENABLE_HTTP=OFF
    cmake --build build
    ctest --test-dir build

Embed via CMake FetchContent:

    include(FetchContent)
    FetchContent_Declare(
        libprom
        GIT_REPOSITORY https://github.com/sonirico/libprom.git
        GIT_TAG        main
        GIT_SHALLOW    TRUE
    )
    set(PROM_ENABLE_HTTP ON CACHE BOOL "" FORCE)
    FetchContent_MakeAvailable(libprom)

    target_link_libraries(my_app PRIVATE prom prom_http)
    target_compile_definitions(my_app PRIVATE PROM_ENABLE_HTTP)


COMPILE-TIME LIMITS
-------------------

Override with -DPROM_MAX_LABELS=N etc. if your application needs more:

    PROM_MAX_LABELS    8     Max label dimensions per metric
    PROM_MAX_SERIES  128     Max time series per metric
    PROM_MAX_METRICS  64     Max metrics per registry
    PROM_MAX_BUCKETS  20     Max histogram buckets (excluding +Inf)


THREAD SAFETY
-------------

    prom_counter_inc/add        lock-free (atomic fetch-add)
    prom_gauge_set/inc/dec      lock-free (atomic store / fetch-add)
    prom_histogram_observe      lock-free (atomic CAS loop for sum)
    prom_registry_render        safe (atomic loads only)
    prom_registry_new/free      NOT safe -- single owner, call at init
    prom_*_new constructors     NOT safe -- call at init before threads

Register all metrics at startup before spawning threads.
Mutate and render from any thread afterwards.


LICENSE
-------

GNU General Public License v3.0 or later.
See the LICENSE file for the full text.
