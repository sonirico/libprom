/*
 * prom_http.c — Optional HTTP /metrics server for libprom.
 * Wraps libmicrohttpd to serve the Prometheus exposition text format.
 *
 * Compile with -DPROM_ENABLE_HTTP and link against libmicrohttpd.
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#ifdef PROM_ENABLE_HTTP

#include "prom.h"
#include <microhttpd.h>
#include <string.h>
#include <stdio.h>

/* Render buffer: 16 KiB is generous for most metric sets */
#ifndef PROM_HTTP_BUF_SIZE
#define PROM_HTTP_BUF_SIZE (16 * 1024)
#endif

static struct MHD_Daemon *s_daemon;
static prom_registry     *s_registry;

static enum MHD_Result
on_request(void *cls, struct MHD_Connection *conn,
           const char *url, const char *method,
           const char *version, const char *upload_data,
           size_t *upload_data_size, void **con_cls)
{
    (void)cls; (void)version; (void)upload_data;
    (void)upload_data_size; (void)con_cls;

    /* Only GET is supported */
    if (strcmp(method, "GET") != 0) {
        struct MHD_Response *resp = MHD_create_response_from_buffer(
            0, "", MHD_RESPMEM_PERSISTENT);
        enum MHD_Result r = MHD_queue_response(
            conn, MHD_HTTP_METHOD_NOT_ALLOWED, resp);
        MHD_destroy_response(resp);
        return r;
    }

    /* Redirect anything that is not /metrics */
    if (strcmp(url, "/metrics") != 0) {
        const char *body = "metrics available at /metrics\n";
        struct MHD_Response *resp = MHD_create_response_from_buffer(
            strlen(body), (void *)body, MHD_RESPMEM_PERSISTENT);
        enum MHD_Result r = MHD_queue_response(conn, MHD_HTTP_NOT_FOUND, resp);
        MHD_destroy_response(resp);
        return r;
    }

    char buf[PROM_HTTP_BUF_SIZE];
    int len = prom_registry_render(s_registry, buf, sizeof(buf));

    struct MHD_Response *resp = MHD_create_response_from_buffer(
        (size_t)len, buf, MHD_RESPMEM_MUST_COPY);
    MHD_add_response_header(resp, "Content-Type",
                            "text/plain; version=0.0.4; charset=utf-8");
    enum MHD_Result r = MHD_queue_response(conn, MHD_HTTP_OK, resp);
    MHD_destroy_response(resp);
    return r;
}

int prom_http_start(prom_registry *r, int port)
{
    if (!r) return -1;
    s_registry = r;

    /* MHD_USE_INTERNAL_SELECT_THREAD was renamed to
     * MHD_USE_INTERNAL_POLLING_THREAD in libmicrohttpd >= 0.9.53.
     * Fall back gracefully for older versions. */
#ifndef MHD_USE_INTERNAL_POLLING_THREAD
#define MHD_USE_INTERNAL_POLLING_THREAD MHD_USE_INTERNAL_SELECT_THREAD
#endif
    s_daemon = MHD_start_daemon(
        MHD_USE_INTERNAL_POLLING_THREAD,
        (uint16_t)port,
        NULL, NULL,
        &on_request, NULL,
        MHD_OPTION_END);

    return s_daemon ? 0 : -1;
}

void prom_http_stop(void)
{
    if (s_daemon) {
        MHD_stop_daemon(s_daemon);
        s_daemon   = NULL;
        s_registry = NULL;
    }
}

#endif /* PROM_ENABLE_HTTP */
