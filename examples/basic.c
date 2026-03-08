/*
 * examples/basic.c — libprom usage example.
 *
 * Demonstrates:
 *  - Creating a registry
 *  - Registering a counter (with labels), a gauge, and a histogram
 *  - Recording observations
 *  - Rendering to exposition text
 *  - (Optional) Starting an HTTP /metrics server on port 9090
 *
 * Build (without HTTP):
 *   gcc -std=c17 -I.. basic.c ../prom.c -o basic
 *
 * Build (with HTTP):
 *   gcc -std=c17 -DPROM_ENABLE_HTTP -I.. basic.c ../prom.c ../prom_http.c \
 *       -lmicrohttpd -o basic
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "prom.h"
#include <stdio.h>
#include <unistd.h>

int main(void)
{
    prom_registry *r = prom_registry_new();
    if (!r) { fputs("prom_registry_new failed\n", stderr); return 1; }

    /* Counter with two labels */
    prom_metric *requests = prom_counter_new(r,
        "http_requests_total", "Total HTTP requests.",
        2, (const char *[]){"method", "status"});

    /* Gauge with no labels */
    prom_metric *active = prom_gauge_new(r,
        "active_connections", "Current active connections.",
        0, NULL);

    /* Histogram with one label */
    static const double latency_bounds[] = {0.005, 0.01, 0.025, 0.05,
                                             0.1, 0.25, 0.5, 1.0, 2.5};
    prom_metric *latency = prom_histogram_new(r,
        "http_request_duration_seconds", "Request latency.",
        1, (const char *[]){"handler"},
        9, latency_bounds);

    /* Record some observations */
    prom_counter_add(requests, (const char *[]){"GET",  "200"}, 42);
    prom_counter_add(requests, (const char *[]){"POST", "201"},  7);
    prom_counter_inc(requests, (const char *[]){"GET",  "404"});

    prom_gauge_set(active, NULL, 13.0);

    prom_histogram_observe(latency, (const char *[]){"/"}, 0.003);
    prom_histogram_observe(latency, (const char *[]){"/"}, 0.120);
    prom_histogram_observe(latency, (const char *[]){"/api"}, 0.550);

    /* Render to stdout */
    char buf[8192];
    prom_registry_render(r, buf, sizeof(buf));
    fputs(buf, stdout);

#ifdef PROM_ENABLE_HTTP
    /* Serve on port 9090 for 60 seconds */
    if (prom_http_start(r, 9090) == 0) {
        printf("Serving /metrics on :9090 — curl http://localhost:9090/metrics\n");
        sleep(60);
        prom_http_stop();
    } else {
        fputs("prom_http_start failed\n", stderr);
    }
#endif

    prom_registry_free(r);
    return 0;
}
