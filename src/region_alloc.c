#define _GNU_SOURCE
#define _POSIX_C_SOURCE 200809L

#include "region_alloc.h"

#include <stdalign.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>

#ifndef MAP_ANONYMOUS
#define MAP_ANONYMOUS MAP_ANON
#endif

#define RA_DEFAULT_CHUNK ((size_t)64u * 1024u)
#define RA_HUGE_PAGE_SIZE ((size_t)2u * 1024u * 1024u)

typedef struct ra_chunk {
    unsigned char *memory;
    size_t capacity;
    size_t mapping_size;
    size_t used;
    int is_huge_page;
    int is_prefaulted;
    struct ra_chunk *next;
} ra_chunk_t;

typedef struct ra_mark_node {
    ra_chunk_t *chunk;
    size_t used;
    size_t total_used;
    size_t allocation_count;
    uint64_t generation;
    struct ra_mark_node *parent;
    struct ra_mark_node *next;
} ra_mark_node_t;

struct ra_region {
    ra_chunk_t *first;
    ra_chunk_t *current;
    size_t chunk_size;
    size_t max_capacity;
    size_t total_capacity;
    size_t used_bytes;
    size_t peak_used;
    size_t allocations;
    uint64_t generation;
    uint32_t flags;
    ra_mark_node_t *mark_nodes;
    ra_mark_node_t *active_mark;
};

static int is_power_of_two(size_t value) {
    return value != 0u && (value & (value - 1u)) == 0u;
}

static int round_up_size(size_t value, size_t alignment, size_t *out) {
    size_t remainder;
    size_t add;
    if (alignment == 0u || out == NULL) return -1;
    remainder = value % alignment;
    add = remainder == 0u ? 0u : alignment - remainder;
    if (value > SIZE_MAX - add) return -1;
    *out = value + add;
    return 0;
}

static size_t system_page_size(void) {
    long value = sysconf(_SC_PAGESIZE);
    return value > 0 ? (size_t)value : 4096u;
}

static int prefault_mapping(unsigned char *memory, size_t length) {
    size_t page = system_page_size();
    volatile unsigned char *bytes = (volatile unsigned char *)memory;
    size_t offset;
    if (memory == NULL || length == 0u) return -1;
    /* Write one byte per page so the mapping is resident and writable. */
    for (offset = 0u; offset < length; offset += page) {
        bytes[offset] = bytes[offset];
    }
    bytes[length - 1u] = bytes[length - 1u];
    return 0;
}

static int map_payload(size_t capacity, uint32_t flags,
                       unsigned char **out_memory, size_t *out_mapping_size,
                       int *out_huge) {
    size_t mapping_size;
    void *mapping = MAP_FAILED;
    int want_huge = (flags & (RA_CONFIG_HUGEPAGES | RA_CONFIG_HUGEPAGES_REQUIRED)) != 0u;
    int require_huge = (flags & RA_CONFIG_HUGEPAGES_REQUIRED) != 0u;

    if (round_up_size(capacity, system_page_size(), &mapping_size) != 0) return -1;

#if defined(__linux__) && defined(MAP_HUGETLB)
    if (want_huge) {
        size_t huge_mapping_size;
        int huge_flags = MAP_PRIVATE | MAP_ANONYMOUS | MAP_HUGETLB;
        if (round_up_size(capacity, RA_HUGE_PAGE_SIZE, &huge_mapping_size) != 0)
            return -1;
#ifdef MAP_HUGE_2MB
        huge_flags |= MAP_HUGE_2MB;
#elif defined(MAP_HUGE_SHIFT)
        huge_flags |= (21 << MAP_HUGE_SHIFT);
#endif
        mapping = mmap(NULL, huge_mapping_size, PROT_READ | PROT_WRITE,
                       huge_flags, -1, 0);
        if (mapping != MAP_FAILED) {
            *out_memory = (unsigned char *)mapping;
            *out_mapping_size = huge_mapping_size;
            *out_huge = 1;
            return 0;
        }
    }
#else
    (void)want_huge;
#endif

    if (require_huge) return -1;
    mapping = mmap(NULL, mapping_size, PROT_READ | PROT_WRITE,
                   MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (mapping == MAP_FAILED) return -1;
    *out_memory = (unsigned char *)mapping;
    *out_mapping_size = mapping_size;
    *out_huge = 0;
    return 0;
}

static ra_chunk_t *chunk_new(size_t capacity, uint32_t flags) {
    ra_chunk_t *chunk = (ra_chunk_t *)calloc(1u, sizeof(*chunk));
    if (chunk == NULL) return NULL;

    if (map_payload(capacity, flags, &chunk->memory, &chunk->mapping_size,
                    &chunk->is_huge_page) != 0) {
        free(chunk);
        return NULL;
    }
    chunk->capacity = capacity;
    if ((flags & RA_CONFIG_PREFAULT) != 0u) {
        if (prefault_mapping(chunk->memory, chunk->mapping_size) != 0) {
            (void)munmap(chunk->memory, chunk->mapping_size);
            free(chunk);
            return NULL;
        }
        chunk->is_prefaulted = 1;
    }
    return chunk;
}

static void peak_update(ra_region_t *region) {
    if (region->used_bytes > region->peak_used) region->peak_used = region->used_bytes;
}

static int chunk_fits(const ra_chunk_t *chunk, size_t size, size_t alignment,
                      uintptr_t *out_address, size_t *out_used) {
    uintptr_t base = (uintptr_t)chunk->memory;
    uintptr_t cursor;
    uintptr_t aligned;
    size_t offset;

    if (chunk->used > UINTPTR_MAX - base) return 0;
    cursor = base + (uintptr_t)chunk->used;
    if (cursor > UINTPTR_MAX - (uintptr_t)(alignment - 1u)) return 0;
    aligned = (cursor + (uintptr_t)(alignment - 1u)) &
              ~((uintptr_t)alignment - (uintptr_t)1u);
    if (aligned < base) return 0;
    offset = (size_t)(aligned - base);
    if (offset > chunk->capacity || size > chunk->capacity - offset) return 0;
    *out_address = aligned;
    *out_used = offset + size;
    return 1;
}

static int append_chunk(ra_region_t *region, size_t minimum_capacity) {
    size_t capacity = region->chunk_size;
    ra_chunk_t *chunk;
    ra_chunk_t *tail;

    if (capacity < minimum_capacity) capacity = minimum_capacity;
    if (region->total_capacity > SIZE_MAX - capacity) return -1;
    if (region->max_capacity != 0u &&
        (region->total_capacity > region->max_capacity ||
         capacity > region->max_capacity - region->total_capacity)) return -1;

    chunk = chunk_new(capacity, region->flags);
    if (chunk == NULL) return -1;

    tail = region->first;
    while (tail->next != NULL) tail = tail->next;
    tail->next = chunk;
    region->current = chunk;
    region->total_capacity += capacity;
    return 0;
}

int ra_create_ex(const ra_config_ex_t *config, ra_region_t **out_region) {
    size_t chunk_size = RA_DEFAULT_CHUNK;
    size_t max_capacity = 0u;
    uint32_t flags = 0u;
    ra_region_t *region;
    ra_chunk_t *first;
    const uint32_t known_flags = RA_CONFIG_PREFAULT | RA_CONFIG_HUGEPAGES |
                                 RA_CONFIG_HUGEPAGES_REQUIRED;

    if (out_region == NULL) return -1;
    *out_region = NULL;
    if (config != NULL) {
        if (config->base.chunk_size != 0u) chunk_size = config->base.chunk_size;
        max_capacity = config->base.max_capacity;
        flags = config->flags;
        if (config->base.chunk_size == 0u && max_capacity != 0u &&
            max_capacity < chunk_size) chunk_size = max_capacity;
    }
    if (chunk_size == 0u || (max_capacity != 0u && max_capacity < chunk_size) ||
        (flags & ~known_flags) != 0u) return -1;
    if ((flags & RA_CONFIG_HUGEPAGES_REQUIRED) != 0u)
        flags |= RA_CONFIG_HUGEPAGES;

    region = (ra_region_t *)calloc(1u, sizeof(*region));
    if (region == NULL) return -1;
    first = chunk_new(chunk_size, flags);
    if (first == NULL) {
        free(region);
        return -1;
    }

    region->first = first;
    region->current = first;
    region->chunk_size = chunk_size;
    region->max_capacity = max_capacity;
    region->total_capacity = chunk_size;
    region->generation = 1u;
    region->flags = flags;
    *out_region = region;
    return 0;
}

int ra_create(const ra_config_t *config, ra_region_t **out_region) {
    ra_config_ex_t extended;
    extended.base.chunk_size = config != NULL ? config->chunk_size : 0u;
    extended.base.max_capacity = config != NULL ? config->max_capacity : 0u;
    extended.flags = 0u;
    return ra_create_ex(&extended, out_region);
}

void ra_destroy(ra_region_t *region) {
    ra_chunk_t *chunk;
    if (region == NULL) return;
    chunk = region->first;
    while (chunk != NULL) {
        ra_chunk_t *next = chunk->next;
        (void)munmap(chunk->memory, chunk->mapping_size);
        free(chunk);
        chunk = next;
    }
    while (region->mark_nodes != NULL) {
        ra_mark_node_t *next = region->mark_nodes->next;
        free(region->mark_nodes);
        region->mark_nodes = next;
    }
    free(region);
}

void *ra_alloc(ra_region_t *region, size_t size, size_t alignment) {
    ra_chunk_t *chunk;
    uintptr_t address;
    size_t new_used;
    size_t padding;

    if (region == NULL || size == 0u) return NULL;
    if (alignment == 0u) alignment = alignof(max_align_t);
    if (!is_power_of_two(alignment)) return NULL;

    chunk = region->current;
    if (chunk_fits(chunk, size, alignment, &address, &new_used)) {
        region->used_bytes += new_used - chunk->used;
        chunk->used = new_used;
        region->allocations++;
        peak_update(region);
        return (void *)address;
    }

    /* Per-region chunk pool: reuse a retained chunk before mapping more memory. */
    for (chunk = region->current->next; chunk != NULL; chunk = chunk->next) {
        chunk->used = 0u;
        if (chunk_fits(chunk, size, alignment, &address, &new_used)) {
            region->current = chunk;
            region->used_bytes += new_used;
            chunk->used = new_used;
            region->allocations++;
            peak_update(region);
            return (void *)address;
        }
    }

    padding = alignment - 1u;
    if (size > SIZE_MAX - padding) return NULL;
    if (append_chunk(region, size + padding) != 0) return NULL;

    chunk = region->current;
    if (!chunk_fits(chunk, size, alignment, &address, &new_used)) return NULL;
    region->used_bytes += new_used;
    chunk->used = new_used;
    region->allocations++;
    peak_update(region);
    return (void *)address;
}

void ra_reset(ra_region_t *region) {
    if (region == NULL) return;
    /* Later chunks are lazily reset when the allocation cursor reaches them. */
    region->first->used = 0u;
    region->current = region->first;
    region->used_bytes = 0u;
    region->allocations = 0u;
    region->active_mark = NULL;
    region->generation++;
    if (region->generation == 0u) region->generation = 1u;
}

ra_mark_t ra_mark(ra_region_t *region) {
    ra_mark_t marker = { NULL, NULL, 0u, 0u, 0u, 0u, NULL };
    ra_mark_node_t *node;
    if (region == NULL) return marker;

    /* Keep immutable mark history so a rewind can invalidate discarded branches. */
    node = (ra_mark_node_t *)calloc(1u, sizeof(*node));
    if (node == NULL) return marker;
    node->chunk = region->current;
    node->used = region->current->used;
    node->total_used = region->used_bytes;
    node->allocation_count = region->allocations;
    node->generation = region->generation;
    node->parent = region->active_mark;
    node->next = region->mark_nodes;
    region->mark_nodes = node;
    region->active_mark = node;

    marker.owner = region;
    marker.chunk = region->current;
    marker.used = region->current->used;
    marker.total_used = region->used_bytes;
    marker.allocation_count = region->allocations;
    marker.generation = region->generation;
    marker.token = node;
    return marker;
}

int ra_rewind(ra_region_t *region, ra_mark_t marker) {
    ra_mark_node_t *node;
    ra_mark_node_t *active;
    if (region == NULL || marker.owner != region ||
        marker.generation != region->generation || marker.token == NULL) return -1;

    /* First establish that the opaque token belongs to this region. */
    for (node = region->mark_nodes; node != NULL && node != marker.token;
         node = node->next) {}
    if (node == NULL || node->generation != region->generation) return -1;

    /* Only marks on the current ancestry are valid. Rewinding drops descendants. */
    for (active = region->active_mark; active != NULL && active != node;
         active = active->parent) {}
    if (active == NULL) return -1;

    if (node->chunk == NULL || node->used > node->chunk->capacity ||
        node->total_used > region->used_bytes) return -1;
    node->chunk->used = node->used;
    region->current = node->chunk;
    region->used_bytes = node->total_used;
    region->allocations = node->allocation_count;
    region->active_mark = node;
    peak_update(region);
    return 0;
}

int ra_get_stats(const ra_region_t *region, ra_stats_t *out_stats) {
    const ra_chunk_t *chunk;
    if (region == NULL || out_stats == NULL) return -1;
    out_stats->total_capacity = region->total_capacity;
    out_stats->used_bytes = region->used_bytes;
    out_stats->peak_used_bytes = region->peak_used;
    out_stats->allocation_count = region->allocations;
    out_stats->chunk_count = 0u;
    out_stats->huge_page_chunks = 0u;
    out_stats->prefaulted_chunks = 0u;
    for (chunk = region->first; chunk != NULL; chunk = chunk->next) {
        out_stats->chunk_count++;
        if (chunk->is_huge_page) out_stats->huge_page_chunks++;
        if (chunk->is_prefaulted) out_stats->prefaulted_chunks++;
    }
    return 0;
}

int ra_prefault(ra_region_t *region) {
    ra_chunk_t *chunk;
    if (region == NULL) return -1;
    for (chunk = region->first; chunk != NULL; chunk = chunk->next) {
        if (!chunk->is_prefaulted) {
            if (prefault_mapping(chunk->memory, chunk->mapping_size) != 0) return -1;
            chunk->is_prefaulted = 1;
        }
    }
    region->flags |= RA_CONFIG_PREFAULT;
    return 0;
}

uint64_t ra_capabilities(void) {
    return RA_CAP_HINTS | RA_CAP_GROUPS | RA_CAP_EPOCHS | RA_CAP_FREE |
           RA_CAP_HUGEPAGES | RA_CAP_PREFAULT;
}
