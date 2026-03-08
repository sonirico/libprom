/*
 * prom.c — Core Prometheus client: registry, metrics, render.
 * No external dependencies beyond libc and C17 stdatomic.
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "prom.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ----------------------------------------------------------------------- */
/* Internal helpers                                                         */
/* ----------------------------------------------------------------------- */

static int labels_match(const prom_series *s,
                        const char *const *vals, int n)
{
    for (int i = 0; i < n; i++) {
        if (s->label_values[i] != vals[i]) {
            if (!s->label_values[i] || !vals[i] ||
                strcmp(s->label_values[i], vals[i]) != 0)
                return 0;
        }
    }
    return 1;
}

static prom_series *find_or_create_series(prom_metric *m,
                                          const char *const *label_values)
{
    int n = m->nlabels;

    for (int i = 0; i < m->nseries; i++) {
        if (labels_match(&m->series[i], label_values, n))
            return &m->series[i];
    }

    if (m->nseries >= PROM_MAX_SERIES)
        return NULL;

    prom_series *s = &m->series[m->nseries++];
    memset(s, 0, sizeof(*s));
    for (int i = 0; i < n; i++)
        s->label_values[i] = label_values ? label_values[i] : NULL;
    return s;
}

static prom_metric *alloc_metric(prom_registry *r,
                                 const char *name, const char *help,
                                 prom_type type,
                                 int nlabels, const char *const *label_names)
{
    if (!r || r->nmetrics >= PROM_MAX_METRICS || nlabels > PROM_MAX_LABELS)
        return NULL;

    prom_metric *m = calloc(1, sizeof(*m));
    if (!m) return NULL;

    m->name    = name;
    m->help    = help ? help : "";
    m->type    = type;
    m->nlabels = nlabels;
    for (int i = 0; i < nlabels; i++)
        m->label_names[i] = label_names[i];

    r->metrics[r->nmetrics++] = m;
    return m;
}

/* ----------------------------------------------------------------------- */
/* Registry                                                                 */
/* ----------------------------------------------------------------------- */

prom_registry *prom_registry_new(void)
{
    return calloc(1, sizeof(prom_registry));
}

void prom_registry_free(prom_registry *r)
{
    if (!r) return;
    for (int i = 0; i < r->nmetrics; i++)
        free(r->metrics[i]);
    free(r);
}

/* ----------------------------------------------------------------------- */
/* Constructors                                                             */
/* ----------------------------------------------------------------------- */

prom_metric *prom_counter_new(prom_registry *r,
                              const char *name, const char *help,
                              int nlabels, const char *const *label_names)
{
    return alloc_metric(r, name, help, PROM_COUNTER, nlabels, label_names);
}

prom_metric *prom_gauge_new(prom_registry *r,
                            const char *name, const char *help,
                            int nlabels, const char *const *label_names)
{
    return alloc_metric(r, name, help, PROM_GAUGE, nlabels, label_names);
}

prom_metric *prom_histogram_new(prom_registry *r,
                                const char *name, const char *help,
                                int nlabels, const char *const *label_names,
                                int nbuckets, const double *bounds)
{
    if (nbuckets > PROM_MAX_BUCKETS) return NULL;

    prom_metric *m = alloc_metric(r, name, help, PROM_HISTOGRAM,
                                  nlabels, label_names);
    if (!m) return NULL;

    m->nbuckets = nbuckets;
    for (int i = 0; i < nbuckets; i++)
        m->bounds[i] = bounds[i];

    return m;
}

/* ----------------------------------------------------------------------- */
/* Mutation                                                                 */
/* ----------------------------------------------------------------------- */

void prom_counter_inc(prom_metric *m, const char *const *label_values)
{
    prom_counter_add(m, label_values, 1);
}

void prom_counter_add(prom_metric *m, const char *const *label_values, int64_t v)
{
    if (!m) return;
    prom_series *s = find_or_create_series(m, label_values);
    if (s) atomic_fetch_add(&s->ival, v);
}

void prom_gauge_set(prom_metric *m, const char *const *label_values, double v)
{
    if (!m) return;
    prom_series *s = find_or_create_series(m, label_values);
    if (s) atomic_store(&s->dval, v);
}

void prom_gauge_inc(prom_metric *m, const char *const *label_values)
{
    if (!m) return;
    prom_series *s = find_or_create_series(m, label_values);
    if (s) atomic_fetch_add(&s->ival, 1);
}

void prom_gauge_dec(prom_metric *m, const char *const *label_values)
{
    if (!m) return;
    prom_series *s = find_or_create_series(m, label_values);
    if (s) atomic_fetch_add(&s->ival, -1);
}

void prom_histogram_observe(prom_metric *m, const char *const *label_values, double v)
{
    if (!m) return;
    prom_series *s = find_or_create_series(m, label_values);
    if (!s) return;

    for (int i = 0; i < m->nbuckets; i++) {
        if (v <= m->bounds[i])
            atomic_fetch_add(&s->buckets[i], 1);
    }
    atomic_fetch_add(&s->buckets[m->nbuckets], 1); /* +Inf always */
    atomic_fetch_add(&s->count, 1);

    /* CAS loop to add v to the double sum atomically */
    double old = atomic_load(&s->dval);
    while (!atomic_compare_exchange_weak(&s->dval, &old, old + v))
        ;
}

/* ----------------------------------------------------------------------- */
/* Exposition text rendering                                                */
/* ----------------------------------------------------------------------- */

#define _APPEND(...) do { \
    int _n = snprintf(buf + off, \
                      cap > (size_t)off ? cap - (size_t)off : 0, \
                      __VA_ARGS__); \
    if (_n > 0) off += _n; \
} while (0)

static int append_labels(char *buf, size_t cap, int off,
                         const prom_metric *m, const prom_series *s,
                         const char *extra_key, const char *extra_val)
{
    if (m->nlabels == 0 && !extra_key)
        return off;

    _APPEND("{");
    int first = 1;
    for (int i = 0; i < m->nlabels; i++) {
        if (!first) _APPEND(",");
        _APPEND("%s=\"%s\"",
                m->label_names[i],
                s->label_values[i] ? s->label_values[i] : "");
        first = 0;
    }
    if (extra_key) {
        if (!first) _APPEND(",");
        _APPEND("%s=\"%s\"", extra_key, extra_val);
    }
    _APPEND("}");
    return off;
}

static const char *type_name(prom_type t)
{
    switch (t) {
    case PROM_COUNTER:   return "counter";
    case PROM_GAUGE:     return "gauge";
    case PROM_HISTOGRAM: return "histogram";
    default:             return "untyped";
    }
}

int prom_registry_render(prom_registry *r, char *buf, size_t cap)
{
    int off = 0;
    if (!r || !buf || cap == 0) return 0;

    for (int mi = 0; mi < r->nmetrics; mi++) {
        prom_metric *m = r->metrics[mi];
        if (!m || m->nseries == 0) continue;

        _APPEND("# HELP %s %s\n", m->name, m->help);
        _APPEND("# TYPE %s %s\n", m->name, type_name(m->type));

        for (int si = 0; si < m->nseries; si++) {
            prom_series *s = &m->series[si];

            if (m->type == PROM_COUNTER) {
                _APPEND("%s", m->name);
                off = append_labels(buf, cap, off, m, s, NULL, NULL);
                _APPEND(" %lld\n", (long long)atomic_load(&s->ival));

            } else if (m->type == PROM_GAUGE) {
                _APPEND("%s", m->name);
                off = append_labels(buf, cap, off, m, s, NULL, NULL);
                double dv = atomic_load(&s->dval);
                int64_t iv = atomic_load(&s->ival);
                /* Prefer double value when non-zero (set via prom_gauge_set) */
                if (dv != 0.0)
                    _APPEND(" %.6g\n", dv);
                else
                    _APPEND(" %lld\n", (long long)iv);

            } else if (m->type == PROM_HISTOGRAM) {
                char le[32];
                for (int b = 0; b < m->nbuckets; b++) {
                    snprintf(le, sizeof(le), "%.3g", m->bounds[b]);
                    _APPEND("%s_bucket", m->name);
                    off = append_labels(buf, cap, off, m, s, "le", le);
                    _APPEND(" %lld\n", (long long)atomic_load(&s->buckets[b]));
                }
                _APPEND("%s_bucket", m->name);
                off = append_labels(buf, cap, off, m, s, "le", "+Inf");
                _APPEND(" %lld\n",
                        (long long)atomic_load(&s->buckets[m->nbuckets]));
                _APPEND("%s_sum", m->name);
                off = append_labels(buf, cap, off, m, s, NULL, NULL);
                _APPEND(" %.6f\n", atomic_load(&s->dval));
                _APPEND("%s_count", m->name);
                off = append_labels(buf, cap, off, m, s, NULL, NULL);
                _APPEND(" %lld\n", (long long)atomic_load(&s->count));
            }
        }
        _APPEND("\n");
    }

    if ((size_t)off < cap)
        buf[off] = '\0';
    else if (cap > 0)
        buf[cap - 1] = '\0';

    return off;
}

#undef _APPEND
