# libprom

Minimal, lock-free [Prometheus](https://prometheus.io) client library for C17.

- **Zero external dependencies** for the core (counter, gauge, histogram, render)
- **Lock-free** via C17 `_Atomic` — safe to instrument from any thread
- **Optional HTTP server** via [libmicrohttpd](https://www.gnu.org/software/libmicrohttpd/) (`-DPROM_ENABLE_HTTP=ON`)
- Single-header API (`prom.h`) — easy to embed in any CMake project via `FetchContent`
- Prometheus [text exposition format 0.0.4](https://prometheus.io/docs/instrumenting/exposition_formats/)

## Quick start

```c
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
```

## API

### Registry

```c
prom_registry *prom_registry_new(void);
void           prom_registry_free(prom_registry *r);
```

### Metric constructors

```c
prom_metric *prom_counter_new(prom_registry *r,
                              const char *name, const char *help,
                              int nlabels, const char *const *label_names);

prom_metric *prom_gauge_new(prom_registry *r,
                            const char *name, const char *help,
                            int nlabels, const char *const *label_names);

prom_metric *prom_histogram_new(prom_registry *r,
                                const char *name, const char *help,
                                int nlabels, const char *const *label_names,
                                int nbuckets, const double *bounds);
```

Pass `nlabels = 0` and `label_names = NULL` for metrics with no labels.

### Counter

```c
void prom_counter_inc(prom_metric *m, const char *const *label_values);
void prom_counter_add(prom_metric *m, const char *const *label_values, int64_t v);
```

### Gauge

```c
void prom_gauge_set(prom_metric *m, const char *const *label_values, double v);
void prom_gauge_inc(prom_metric *m, const char *const *label_values);
void prom_gauge_dec(prom_metric *m, const char *const *label_values);
```

### Histogram

```c
void prom_histogram_observe(prom_metric *m, const char *const *label_values, double v);
```

### Timing helpers

```c
struct timespec prom_now(void);               /* CLOCK_MONOTONIC */
double          prom_elapsed_s(struct timespec start);
```

### Render

```c
int prom_registry_render(prom_registry *r, char *buf, size_t cap);
```

Returns bytes written (excluding NUL). Thread-safe.

### HTTP server (optional)

```c
int  prom_http_start(prom_registry *r, int port);
void prom_http_stop(void);
```

Available only when compiled with `-DPROM_ENABLE_HTTP` and linked against `libmicrohttpd`.

## Build

### Standalone

```sh
cmake -B build -DPROM_ENABLE_HTTP=ON
cmake --build build
ctest --test-dir build
```

### Embed in your project via CMake FetchContent

```cmake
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
```

### Compile-time limits

Override via compiler flags if your application has more metrics or series:

| Macro             | Default | Description                        |
|-------------------|---------|------------------------------------|
| PROM_MAX_LABELS   | 8       | Max label dimensions per metric    |
| PROM_MAX_SERIES   | 128     | Max time series per metric         |
| PROM_MAX_METRICS  | 64      | Max metrics per registry           |
| PROM_MAX_BUCKETS  | 20      | Max histogram buckets (excl. +Inf) |

## Thread safety

| Operation                  | Thread-safe |
|----------------------------|-------------|
| `prom_counter_inc/add`     | Yes (lock-free) |
| `prom_gauge_set/inc/dec`   | Yes (lock-free) |
| `prom_histogram_observe`   | Yes (lock-free) |
| `prom_registry_render`     | Yes (atomic loads) |
| `prom_registry_new/free`   | No (single owner) |
| `prom_*_new` constructors  | No (call at init) |

Register all metrics at startup before spawning threads. Then mutate and render freely from any thread.

## License

[GNU General Public License v3.0 or later](LICENSE)
