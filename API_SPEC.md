# Arenix provisional API specification

**This is not the official ACM API specification.** It documents the local interface created because the Project Drive `region_alloc.h` and `API_SPEC.md` were not supplied. Replace it with the official contract before submission.

## Core API (`include/region_alloc.h`)

- `ra_create(config, out)`: creates a region; zero chunk size selects the implementation default; zero max capacity means unlimited retained payload capacity.
- `ra_create_ex(config, out)`: extended creation with `RA_CONFIG_PREFAULT`, `RA_CONFIG_HUGEPAGES`, and `RA_CONFIG_HUGEPAGES_REQUIRED`.
- `ra_alloc(region, size, alignment)`: returns an aligned pointer or `NULL`; size zero is rejected; alignment zero selects `max_align_t`; explicit alignment must be a power of two.
- `ra_reset`: clears logical usage and invalidates old marks, retaining chunks for reuse.
- `ra_mark`: snapshots owner, current chunk, used offset and usage counters in an opaque marker. Active mark snapshots are stored in a reusable geometrically grown stack; repeated marks at the current top position reuse the existing entry. Each new entry gets a monotonic ID so reused stack slots cannot validate stale markers. Stack growth may fail, in which case an invalid marker is returned.
- `ra_rewind`: validates the marker's active-stack index and unique ID in O(1), restores its snapshot, and truncates all descendants. Stale markers remain invalid if a stack slot is later reused. Callers must treat marks as opaque and use only values returned by `ra_mark`.
- `ra_get_stats`: fills current/peak usage, retained capacity, allocation count, chunk count, huge-page count and prefaulted-chunk count.
- `ra_prefault`: touches every page in currently retained chunks and enables prefaulting on future growth.
- `ra_capabilities`: reports implemented optional capabilities.
- `ra_destroy`: unmaps all retained chunks and releases the reusable mark-stack storage.

## Optional policy API (`include/region_alloc_ext.h`)

This interface is an explicit local design choice, not a claim about the unavailable official signatures.

- `ra_advanced_create(config, epoch_count, out)`: creates independent hot/cold streams, lazy per-group streams, and an epoch ring. A zero epoch count selects three slots.
- `ra_alloc_hint(ctx, size, alignment, RA_HINT_HOT|RA_HINT_COLD)`: segregates allocations into separate streams.
- `ra_alloc_group(ctx, group_id, size, alignment)`: allocates sequentially within a group-specific stream.
- `ra_epoch_alloc(ctx, size, alignment)`: allocates from the active epoch.
- `ra_epoch_rotate(ctx)`: advances to the next epoch and resets that slot before reuse.
- `ra_alloc_reusable(ctx, size, alignment)`: allocates a separately managed block, preferring the most recently freed fitting block.
- `ra_free_reusable(ctx, ptr)`: returns a live block allocated by the same context to its free list; double free and foreign pointers return an error.
- `ra_advanced_reset`: resets all region streams and returns the epoch cursor to slot zero; it does not implicitly free active individually allocated blocks.
- `ra_advanced_destroy`: releases all policy streams and all reusable blocks.

## Capability bits

`RA_CAP_HINTS`, `RA_CAP_GROUPS`, `RA_CAP_EPOCHS`, `RA_CAP_FREE`, `RA_CAP_HUGEPAGES`, and `RA_CAP_PREFAULT` are currently reported. The first four are implemented by the optional policy API. The final two are implemented by the core extended configuration API.

## Semantics and limitations

- The allocator is single-threaded; concurrent access requires external synchronization and is unsupported.
- The free-list API is separate from the region API. It allocates backing blocks individually and uses metadata; it does not make arbitrary `ra_alloc` pointers individually freeable.
- Co-location is best-effort adjacency within a group's region stream, not a guarantee that all members fit one cache line.
- Hot/cold segregation separates streams; it does not infer access frequency.
- Epoch rotation is constant-time at the logical level and retains slot capacity; it does not reclaim physical mappings on each rotation.
- Huge pages require Linux hugetlb support and reserved 2 MiB pages; best-effort mode falls back to ordinary pages.
- Marker values are opaque. Rewind validates the marker's active stack position and unique ID; forged/corrupted markers are outside the local contract.
