#ifndef PROM_H
#define PROM_H
/*
 * prom.h — Minimal lock-free Prometheus client library for C17.
 *
 * Provides counters, gauges, and histograms with Prometheus exposition
 * text rendering (text/plain; version=0.0.4).
 *
 * All label names and values are BORROWED pointers. The caller must ensure
 * they outlive the registry.
 *
 * Thread safety: mutation functions (prom_counter_inc, etc.) are lock-free
 * via C17 _Atomic. prom_registry_render() may be called concurrently from
 * any thread. prom_registry_new/free are NOT thread-safe and must be called
 * from a single owner thread.
 *
 * Optional HTTP server (prom_http_start / prom_http_stop) requires
 * libmicrohttpd and is only available when compiled with -DPROM_ENABLE_HTTP.
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include <stdatomic.h>
#include <stddef.h>
#include <stdint.h>
#include <time.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ----------------------------------------------------------------------- */
/* Compile-time limits (override with -DPROM_MAX_LABELS=N etc.)            */
/* ----------------------------------------------------------------------- */
#ifndef PROM_MAX_LABELS
#define PROM_MAX_LABELS  8
#endif

#ifndef PROM_MAX_SERIES
#define PROM_MAX_SERIES  128
#endif

#ifndef PROM_MAX_METRICS
#define PROM_MAX_METRICS 64
#endif

#ifndef PROM_MAX_BUCKETS
#define PROM_MAX_BUCKETS 20
#endif

/* ----------------------------------------------------------------------- */
/* Metric types                                                             */
/* ----------------------------------------------------------------------- */
typedef enum {
    PROM_COUNTER,
    PROM_GAUGE,
    PROM_HISTOGRAM,
} prom_type;

/* A single time series: one unique combination of label values */
typedef struct {
    const char      *label_values[PROM_MAX_LABELS];
    _Atomic int64_t  ival;   /* counter value / gauge integer value */
    _Atomic double   dval;   /* gauge double value / histogram sum  */

    /* histogram only */
    _Atomic int64_t  buckets[PROM_MAX_BUCKETS + 1]; /* +1 for +Inf */
    _Atomic int64_t  count;
} prom_series;

/* A named metric with N label dimensions */
typedef struct {
    const char  *name;
    const char  *help;
    prom_type    type;

    int          nlabels;
    const char  *label_names[PROM_MAX_LABELS];

    /* histogram: finite upper bounds in ascending order */
    int          nbuckets;
    double       bounds[PROM_MAX_BUCKETS];

    prom_series  series[PROM_MAX_SERIES];
    int          nseries;
} prom_metric;

/* Registry: owns a set of metrics */
typedef struct {
    prom_metric *metrics[PROM_MAX_METRICS];
    int          nmetrics;
} prom_registry;

/* ----------------------------------------------------------------------- */
/* Registry lifecycle                                                       */
/* ----------------------------------------------------------------------- */

/** Allocate a new empty registry. Returns NULL on OOM. */
prom_registry *prom_registry_new(void);

/** Free a registry and all metrics it owns. */
void           prom_registry_free(prom_registry *r);

/* ----------------------------------------------------------------------- */
/* Metric constructors                                                      */
/* All return NULL on error (OOM, limits exceeded).                         */
/* ----------------------------------------------------------------------- */

prom_metric *prom_counter_new(prom_registry *r,
                              const char *name, const char *help,
                              int nlabels, const char *const *label_names);

prom_metric *prom_gauge_new(prom_registry *r,
                            const char *name, const char *help,
                            int nlabels, const char *const *label_names);

/**
 * nbuckets: number of finite upper bounds.
 * bounds:   array of nbuckets values in ascending order.
 * A +Inf bucket is always added automatically.
 */
prom_metric *prom_histogram_new(prom_registry *r,
                                const char *name, const char *help,
                                int nlabels, const char *const *label_names,
                                int nbuckets, const double *bounds);

/* ----------------------------------------------------------------------- */
/* Mutation — all lock-free                                                 */
/*                                                                          */
/* label_values: array of nlabels C-strings, or NULL when nlabels == 0.    */
/* Unknown label combinations create a new series (up to PROM_MAX_SERIES). */
/* ----------------------------------------------------------------------- */

void prom_counter_inc(prom_metric *m, const char *const *label_values);
void prom_counter_add(prom_metric *m, const char *const *label_values, int64_t v);

void prom_gauge_set(prom_metric *m, const char *const *label_values, double v);
void prom_gauge_inc(prom_metric *m, const char *const *label_values);
void prom_gauge_dec(prom_metric *m, const char *const *label_values);

void prom_histogram_observe(prom_metric *m, const char *const *label_values, double v);

/* ----------------------------------------------------------------------- */
/* Exposition text                                                          */
/* ----------------------------------------------------------------------- */

/**
 * Render all metrics in Prometheus text exposition format (0.0.4).
 * Writes into buf[0..cap-1], always NUL-terminates if cap > 0.
 * Returns the number of bytes written (excluding NUL).
 */
int prom_registry_render(prom_registry *r, char *buf, size_t cap);

/* ----------------------------------------------------------------------- */
/* HTTP /metrics server — requires -DPROM_ENABLE_HTTP and libmicrohttpd    */
/* ----------------------------------------------------------------------- */
#ifdef PROM_ENABLE_HTTP

/**
 * Start an HTTP server on the given port serving GET /metrics.
 * Runs in its own internal thread (MHD_USE_INTERNAL_SELECT_THREAD).
 * Returns 0 on success, -1 on error.
 */
int  prom_http_start(prom_registry *r, int port);

/** Stop the HTTP server started with prom_http_start(). */
void prom_http_stop(void);

#endif /* PROM_ENABLE_HTTP */

/* ----------------------------------------------------------------------- */
/* Timing helpers (inline, no external deps)                               */
/* ----------------------------------------------------------------------- */

/** Return current CLOCK_MONOTONIC time. */
static inline struct timespec prom_now(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts;
}

/** Return seconds elapsed since start (CLOCK_MONOTONIC). */
static inline double prom_elapsed_s(struct timespec start)
{
    struct timespec end;
    clock_gettime(CLOCK_MONOTONIC, &end);
    return (double)(end.tv_sec  - start.tv_sec)
         + (double)(end.tv_nsec - start.tv_nsec) / 1e9;
}

#ifdef __cplusplus
}
#endif

#endif /* PROM_H */
