# Arenix provisional API specification

**Not the official ACM specification.** This API was authored from the assignment brief because the official header and contract were not present in the supplied files. Reconcile it with the official contract if found.

- `ra_create`: creates a region and first chunk. Null config defaults to 64 KiB and unlimited capacity. Zero chunk size selects 64 KiB; zero max capacity means unlimited. A nonzero maximum must be at least the initial chunk size.
- `ra_alloc`: zero alignment selects `_Alignof(max_align_t)`; other alignments must be powers of two. Zero-size and invalid requests return NULL. The fast path aligns the absolute cursor and uses subtraction-based bounds checking. Slow path reuses later retained chunks or appends a chunk sized for the request and worst-case padding.
- `max_capacity` limits total retained chunk payload capacity, not metadata.
- `ra_reset`: clears all used offsets, selects the first chunk, and invalidates prior markers by incrementing generation. Chunks remain allocated for reuse.
- `ra_mark`: captures region identity, current chunk, used offset, total used bytes, allocation count and generation. `ra_rewind`: accepts a marker from the same region and generation, restores the saved offset and clears later chunks. Marker values must be obtained from `ra_mark`, not forged, and not used after destroy. Rewind is O(1).
- Statistics: total retained payload capacity, bytes used through current chunk (including alignment padding), peak observed used bytes, retained chunk count, successful allocation count since create/reset (rewind restores the allocation count captured by its marker).
- `ra_capabilities` advertises the optional mechanisms implemented by this provisional API. The exact optional capability contract must be reconciled with the official header when it becomes available.

## Week 2 extensions (provisional)

- `ra_config_ex_t` embeds the original `ra_config_t` and adds opt-in flags.
- `RA_CONFIG_PREFAULT` touches one byte per OS page when each chunk is mapped.
- `RA_CONFIG_HUGEPAGES` attempts Linux 2 MiB `MAP_HUGETLB` mappings and falls
  back to ordinary anonymous mappings if huge pages are unavailable.
- `RA_CONFIG_HUGEPAGES_REQUIRED` requires huge-page mapping; creation or chunk
  growth fails if the OS cannot provide it. It implies `RA_CONFIG_HUGEPAGES`.
- `ra_create_ex` creates a region using the extended configuration. The
  original `ra_create` remains source-compatible and requests no optional policy.
- `ra_prefault` touches all currently retained chunks and enables prefaulting
  for chunks added later.
- `ra_get_stats` reports huge-page-backed and prefaulted chunk counts.
- `ra_capabilities` advertises pre-faulting and huge-page request support. A
  capability means the implementation supports the mechanism; a best-effort
  huge-page request may still fall back. Use `RA_CONFIG_HUGEPAGES_REQUIRED`
  when fallback is not acceptable.
- Chunks are retained as a per-region pool. Reset and rewind move the logical
  cursor without releasing chunk mappings; later chunks are lazily reset when
  the allocation cursor reaches them. This keeps reset and rewind O(1).
