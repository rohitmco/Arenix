#ifndef ARENIX_REGION_ALLOC_EXT_H
#define ARENIX_REGION_ALLOC_EXT_H
#include "region_alloc.h"
#ifdef __cplusplus
extern "C" {
#endif

typedef struct ra_advanced ra_advanced_t;
typedef enum ra_hint { RA_HINT_HOT = 1, RA_HINT_COLD = 2 } ra_hint_t;

/* Optional policy layer. These extension signatures are provisional because
 * the official Project Drive header/API_SPEC were not available. */
int ra_advanced_create(const ra_config_t *config, size_t epoch_count, ra_advanced_t **out);
void ra_advanced_destroy(ra_advanced_t *ctx);
void *ra_alloc_hint(ra_advanced_t *ctx, size_t size, size_t alignment, ra_hint_t hint);
void *ra_alloc_group(ra_advanced_t *ctx, uint64_t group_id, size_t size, size_t alignment);
void *ra_epoch_alloc(ra_advanced_t *ctx, size_t size, size_t alignment);
int ra_epoch_rotate(ra_advanced_t *ctx);
void *ra_alloc_reusable(ra_advanced_t *ctx, size_t size, size_t alignment);
int ra_free_reusable(ra_advanced_t *ctx, void *ptr);
void ra_advanced_reset(ra_advanced_t *ctx);
#ifdef __cplusplus
}
#endif
#endif
