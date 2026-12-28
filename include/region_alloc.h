#ifndef ARENIX_REGION_ALLOC_H
#define ARENIX_REGION_ALLOC_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct ra_region ra_region_t;

typedef struct ra_config {
    size_t chunk_size;
    size_t max_capacity;
} ra_config_t;

typedef struct ra_config_ex {
    ra_config_t base;
    uint32_t flags;
} ra_config_ex_t;

typedef struct ra_mark {
    const void *owner;
    const void *chunk;
    size_t used;
    size_t total_used;
    size_t allocation_count;
    uint64_t generation;
    const void *token;
} ra_mark_t;

typedef struct ra_stats {
    size_t total_capacity;
    size_t used_bytes;
    size_t peak_used_bytes;
    size_t chunk_count;
    size_t allocation_count;
    size_t huge_page_chunks;
    size_t prefaulted_chunks;
} ra_stats_t;

enum {
    RA_CAP_HINTS     = UINT64_C(1) << 0,
    RA_CAP_GROUPS    = UINT64_C(1) << 1,
    RA_CAP_EPOCHS    = UINT64_C(1) << 2,
    RA_CAP_FREE       = UINT64_C(1) << 3,
    RA_CAP_HUGEPAGES  = UINT64_C(1) << 4,
    RA_CAP_PREFAULT   = UINT64_C(1) << 5
};

enum {
    /* Touch each page when its chunk is created and on future growth. */
    RA_CONFIG_PREFAULT = 1u << 0,
    /* Try Linux 2 MiB hugetlb pages; fall back to normal pages if unavailable. */
    RA_CONFIG_HUGEPAGES = 1u << 1,
    /* Require hugetlb pages; creation/growth fails instead of falling back. */
    RA_CONFIG_HUGEPAGES_REQUIRED = 1u << 2
};

/* Legacy/default configuration entry point. */
int ra_create(const ra_config_t *config, ra_region_t **out_region);
/* Extended entry point for opt-in Week 2 memory policies. */
int ra_create_ex(const ra_config_ex_t *config, ra_region_t **out_region);
void ra_destroy(ra_region_t *region);
void *ra_alloc(ra_region_t *region, size_t size, size_t alignment);
void ra_reset(ra_region_t *region);
ra_mark_t ra_mark(ra_region_t *region);
int ra_rewind(ra_region_t *region, ra_mark_t marker);
int ra_get_stats(const ra_region_t *region, ra_stats_t *out_stats);
uint64_t ra_capabilities(void);

/* Prefault all currently retained chunks and enable prefaulting on future growth. */
int ra_prefault(ra_region_t *region);

#ifdef __cplusplus
}
#endif
#endif
