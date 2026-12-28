# Arenix — design and implementation notes

**Date:** 28 December 2026  
**Status:** Provisional implementation derived from the supplied assignment brief. The official `region_alloc.h`, `API_SPEC.md`, and conformance harness were not supplied; this document does not claim official API conformance.

## 1. Goals and scope

Arenix is a single-threaded C11 region allocator. The intended workload has bulk lifetimes (request, frame, batch or message) and benefits from cheap allocation and bulk reclamation. The implementation focuses on an aligned bump-pointer path, bounded growth, constant-time logical reset/rewind, page pre-faulting, best-effort explicit huge pages, and retained chunk reuse.

## 2. Memory layout

A region descriptor owns a singly linked list of chunk descriptors. A chunk descriptor stores the base address, logical payload capacity, mapping length, used offset, huge-page and pre-fault status, and next pointer. Payloads are anonymous `mmap` mappings; chunk and region metadata are allocated separately with `calloc`. The region stores the first and current chunk, default chunk size, maximum retained payload capacity, total capacity, current/peak used-byte counters, allocation count, marker generation and memory-policy flags.

Using separate mappings makes payload release explicit with `munmap`, allows a best-effort `MAP_HUGETLB` attempt, and makes page touching possible before application allocations. Metadata allocation and chunk mapping happen only on create/growth paths, not on a successful bump allocation.

## 3. Allocation fast and slow paths

`ra_alloc` rejects null regions, zero sizes and non-power-of-two explicit alignments. Alignment zero selects `_Alignof(max_align_t)`. It computes an aligned absolute cursor, checks integer overflow, and checks remaining capacity using subtraction (`size <= capacity - offset`) to avoid end-pointer overflow. On success it advances the chunk offset and statistics and returns the aligned pointer. This path performs no locks, atomics or system calls.

If the current chunk cannot fit, the slow path searches later retained chunks. A candidate's used offset is reset before testing it. If no retained chunk fits, the allocator appends a mapping with capacity at least the configured chunk size and large enough for the request plus worst-case alignment padding. The configured maximum applies to total retained payload capacity. Mapping or capacity failure returns `NULL`.

## 4. Reset, marks and rewind

Reset sets the first chunk's used offset to zero, selects it as current, clears logical usage/allocation counters and advances the generation. Later chunks are reset lazily when visited by a subsequent allocation. Rewind validates the marker's region identity and generation, restores its saved chunk offset and counters, and selects the marked chunk. Later chunks are also reset lazily. Thus reset and rewind do constant logical work and retain all mappings for reuse.

Markers are opaque values and must be obtained from `ra_mark`; the provisional implementation assumes callers do not forge or corrupt marker fields. A marker cannot be reused after reset or destroy. The official marker validity rules must be checked against the missing API specification.

## 5. Pre-faulting and huge pages

`RA_CONFIG_PREFAULT` touches one byte per OS page (plus the final byte) when a chunk is created. `ra_prefault` applies the same operation to all retained chunks and enables it for future growth. This shifts first-write page faults into warm-up, at the cost of touching and dirtying pages earlier.

On Linux with `MAP_HUGETLB`, best-effort huge-page mode attempts explicit 2 MiB hugetlb mappings for chunk capacities that are multiples of 2 MiB. If the host cannot supply them, normal anonymous mappings are used. Required mode fails instead of falling back. This is not a claim that Transparent Huge Pages are enabled. The test host reported no configured hugetlb pages, so only the fallback path was exercised in this environment.

## 6. Chunk pool

The retained linked list is a per-region pool. Reset/rewind do not unmap chunks; future allocations reuse them before requesting more mappings. This removes repeated mapping/unmapping for recurring burst workloads. The trade-off is retained peak capacity until `ra_destroy`; no trim API is currently provided.

## 7. Testing and benchmark methodology

Local tests cover lifecycle, alignment, growth and capacity, marks/rewind, reset reuse, pre-faulting on create and growth, explicit pre-faulting, best-effort huge-page fallback, and invalid inputs. GCC Release, GCC ASan/UBSan, and Clang Release builds were run locally; each passed the project's local CTest target (10 test groups inside the test executable). These are not the assignment's official 23 conformance tests.

The benchmark executable reports per-operation mean, p50, p99 and p99.9 latency samples for fixed 16/64/256-byte allocations, mixed sizes/alignments, and burst-of-64 plus rewind. It also measures repeated linked-list traversals after constructing lists using Arenix or libc `malloc`. The committed CSV and plot are one run in a shared Linux container. Per-call clock reads add measurement overhead; scheduler noise, CPU frequency, allocator warm-up, and the shared host affect results. The results are smoke evidence only, not a controlled performance comparison. Hardware counters, jemalloc, mimalloc, `std::pmr`, reference allocator and the official benchmark framework were not available.

## 8. Capability status

Only pre-faulting and huge-page request support are advertised. The following optional features from the brief are not implemented: hot/cold segregation (`RA_CAP_HINTS`), co-location groups (`RA_CAP_GROUPS`), epoch rotation (`RA_CAP_EPOCHS`) and individual free-list reuse (`RA_CAP_FREE`). Their API signatures and precise contracts were not in the supplied brief, so inventing interfaces would risk incompatibility with the official harness.

## 9. Limitations and next validation steps

- Replace/reconcile the provisional header and API spec with the official Project Drive files and run the official 23-test suite in standard and sanitizer modes.
- Implement and test further optional features only against their official API contracts.
- Repeat benchmarks on target hardware, include full baselines and hardware counters, and investigate tail-latency outliers.
- Validate actual huge-page acquisition on a host with reserved hugetlb pages.
- Record the requested short demonstration video and include it in the submission.
- Preserve authentic incremental Git history. This working directory has no original Git history; historical commits must not be fabricated.
- Export complete, unedited AI conversation histories and declare all code-completion tools. The included AI disclosure is not a substitute for those required exports.
