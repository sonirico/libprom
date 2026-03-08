/*
 * tests/test_render.c — Unit tests for prom_registry_render().
 *
 * Minimal test runner: each test function returns 0 on pass, 1 on fail.
 * Exit code equals the number of failed tests.
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "prom.h"
#include <stdio.h>
#include <string.h>

/* ----------------------------------------------------------------------- */
/* Minimal assertion helpers                                                */
/* ----------------------------------------------------------------------- */

static int g_failures = 0;

#define ASSERT(cond) do { \
    if (!(cond)) { \
        fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
        g_failures++; \
    } \
} while (0)

#define ASSERT_CONTAINS(haystack, needle) do { \
    if (!strstr((haystack), (needle))) { \
        fprintf(stderr, "FAIL %s:%d: expected to find:\n  [%s]\nin:\n  [%s]\n", \
                __FILE__, __LINE__, (needle), (haystack)); \
        g_failures++; \
    } \
} while (0)

#define ASSERT_NOT_CONTAINS(haystack, needle) do { \
    if (strstr((haystack), (needle))) { \
        fprintf(stderr, "FAIL %s:%d: did NOT expect to find:\n  [%s]\nin:\n  [%s]\n", \
                __FILE__, __LINE__, (needle), (haystack)); \
        g_failures++; \
    } \
} while (0)

/* ----------------------------------------------------------------------- */
/* Tests                                                                    */
/* ----------------------------------------------------------------------- */

static void test_counter_no_labels(void)
{
    prom_registry *r = prom_registry_new();
    prom_metric *c = prom_counter_new(r, "total_ops", "Operations.", 0, NULL);

    prom_counter_add(c, NULL, 5);
    prom_counter_inc(c, NULL);

    char buf[2048];
    prom_registry_render(r, buf, sizeof(buf));

    ASSERT_CONTAINS(buf, "# HELP total_ops Operations.");
    ASSERT_CONTAINS(buf, "# TYPE total_ops counter");
    ASSERT_CONTAINS(buf, "total_ops 6");

    prom_registry_free(r);
}

static void test_counter_with_labels(void)
{
    prom_registry *r = prom_registry_new();
    prom_metric *c = prom_counter_new(r, "http_requests_total", "Requests.",
                                      2, (const char *[]){"method", "code"});

    prom_counter_add(c, (const char *[]){"GET", "200"}, 10);
    prom_counter_add(c, (const char *[]){"POST", "201"}, 3);

    char buf[2048];
    prom_registry_render(r, buf, sizeof(buf));

    ASSERT_CONTAINS(buf, "http_requests_total{method=\"GET\",code=\"200\"} 10");
    ASSERT_CONTAINS(buf, "http_requests_total{method=\"POST\",code=\"201\"} 3");

    prom_registry_free(r);
}

static void test_gauge_set(void)
{
    prom_registry *r = prom_registry_new();
    prom_metric *g = prom_gauge_new(r, "temperature_celsius", "Temp.", 0, NULL);

    prom_gauge_set(g, NULL, 36.6);

    char buf[2048];
    prom_registry_render(r, buf, sizeof(buf));

    ASSERT_CONTAINS(buf, "# TYPE temperature_celsius gauge");
    ASSERT_CONTAINS(buf, "temperature_celsius 36.6");

    prom_registry_free(r);
}

static void test_gauge_inc_dec(void)
{
    prom_registry *r = prom_registry_new();
    prom_metric *g = prom_gauge_new(r, "workers", "Active workers.", 0, NULL);

    prom_gauge_inc(g, NULL);
    prom_gauge_inc(g, NULL);
    prom_gauge_dec(g, NULL);

    char buf[2048];
    prom_registry_render(r, buf, sizeof(buf));

    ASSERT_CONTAINS(buf, "workers 1");

    prom_registry_free(r);
}

static void test_histogram(void)
{
    prom_registry *r = prom_registry_new();
    static const double bounds[] = {0.1, 0.5, 1.0};
    prom_metric *h = prom_histogram_new(r,
        "rpc_duration_seconds", "RPC latency.",
        1, (const char *[]){"service"},
        3, bounds);

    prom_histogram_observe(h, (const char *[]){"auth"}, 0.05);  /* bucket 0.1 */
    prom_histogram_observe(h, (const char *[]){"auth"}, 0.3);   /* bucket 0.5 */
    prom_histogram_observe(h, (const char *[]){"auth"}, 2.0);   /* +Inf only  */

    char buf[4096];
    prom_registry_render(r, buf, sizeof(buf));

    ASSERT_CONTAINS(buf, "# TYPE rpc_duration_seconds histogram");
    /* bucket le=0.1: only the 0.05 observation fits */
    ASSERT_CONTAINS(buf, "rpc_duration_seconds_bucket{service=\"auth\",le=\"0.1\"} 1");
    /* bucket le=0.5: 0.05 + 0.3 */
    ASSERT_CONTAINS(buf, "rpc_duration_seconds_bucket{service=\"auth\",le=\"0.5\"} 2");
    /* bucket le=1: same two */
    ASSERT_CONTAINS(buf, "rpc_duration_seconds_bucket{service=\"auth\",le=\"1\"} 2");
    /* +Inf: all three */
    ASSERT_CONTAINS(buf, "rpc_duration_seconds_bucket{service=\"auth\",le=\"+Inf\"} 3");
    ASSERT_CONTAINS(buf, "rpc_duration_seconds_count{service=\"auth\"} 3");

    prom_registry_free(r);
}

static void test_empty_registry(void)
{
    prom_registry *r = prom_registry_new();
    char buf[256];
    int n = prom_registry_render(r, buf, sizeof(buf));
    /* Nothing registered — output is empty */
    ASSERT(n == 0);
    ASSERT(buf[0] == '\0');
    prom_registry_free(r);
}

static void test_counter_accumulates(void)
{
    prom_registry *r = prom_registry_new();
    prom_metric *c = prom_counter_new(r, "events", "Events.", 0, NULL);

    for (int i = 0; i < 100; i++)
        prom_counter_inc(c, NULL);

    char buf[512];
    prom_registry_render(r, buf, sizeof(buf));
    ASSERT_CONTAINS(buf, "events 100");

    prom_registry_free(r);
}

static void test_multiple_label_series(void)
{
    prom_registry *r = prom_registry_new();
    prom_metric *c = prom_counter_new(r, "cache_hits", "Cache hits.",
                                      1, (const char *[]){"tier"});

    prom_counter_add(c, (const char *[]){"L1"}, 100);
    prom_counter_add(c, (const char *[]){"L2"}, 200);
    prom_counter_add(c, (const char *[]){"L3"}, 50);

    char buf[2048];
    prom_registry_render(r, buf, sizeof(buf));

    ASSERT_CONTAINS(buf, "cache_hits{tier=\"L1\"} 100");
    ASSERT_CONTAINS(buf, "cache_hits{tier=\"L2\"} 200");
    ASSERT_CONTAINS(buf, "cache_hits{tier=\"L3\"} 50");

    prom_registry_free(r);
}

/* ----------------------------------------------------------------------- */
/* Runner                                                                   */
/* ----------------------------------------------------------------------- */

int main(void)
{
    test_counter_no_labels();
    test_counter_with_labels();
    test_gauge_set();
    test_gauge_inc_dec();
    test_histogram();
    test_empty_registry();
    test_counter_accumulates();
    test_multiple_label_series();

    if (g_failures == 0)
        printf("All tests passed.\n");
    else
        fprintf(stderr, "%d test(s) FAILED.\n", g_failures);

    return g_failures;
}
