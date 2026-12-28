# Arenix — design and implementation report

**Project:** A Cache-Aware Region Allocator  
**Implementation:** C11, Linux x86-64  
**Date:** 28 December 2026  
**Status:** Provisional implementation; official API compatibility is unverified.

> The official Project Drive `region_alloc.h`, `API_SPEC.md`, and conformance package were not available in the supplied materials. The local core and extension headers are provisional. This report describes the code that is actually present; it does not claim that the official 23 tests pass.

## 1. Problem and design goals

General-purpose allocators must support many object sizes, arbitrary free order, concurrency and heap fragmentation. A region allocator narrows the problem: objects are allocated during a bounded phase and reclaimed together. The common allocation path can therefore be reduced to alignment, a capacity check and a cursor update. The main goals are:

1. Keep successful allocations in a warm chunk free of system calls, locks and atomics.
2. Move mapping and optional page touching into creation/growth or explicit warm-up.
3. Reuse retained chunks across bursts rather than repeatedly map and unmap them.
4. Offer separate placement policies for different lifetime/access patterns.
5. Measure latency distributions and data-structure traversal, not only a mean allocation time.

The implementation is deliberately single-threaded. It is not a replacement for `malloc` when objects have unrelated lifetimes or require independent destruction.

## 2. Core memory layout

A region descriptor stores:

- first and current chunk pointers;
- default chunk size and maximum retained payload capacity;
- total retained capacity, current logical used bytes, peak used bytes and allocation count;
- marker generation and page-policy flags.

Each chunk descriptor stores:

- payload base address and logical capacity;
- actual mapping length (page-rounded independently of logical capacity);
- current bump offset;
- huge-page and prefault state;
- pointer to the next retained chunk.

Payload bytes are anonymous `mmap` mappings. Metadata is allocated separately with `calloc`. Keeping metadata outside payload avoids consuming user allocation space for chunk headers and makes `munmap` straightforward. The first chunk is mapped during creation. Additional chunks are mapped only on the growth slow path. The default chunk size is 64 KiB in this provisional implementation.

The configured capacity limit applies to the sum of retained payload capacities. Reset and rewind do not release chunks, so the retained capacity remains at its high-water mark until destruction. This is intentional for recurring request/batch workloads, but it can retain more memory than the current live set.

## 3. Allocation fast path and slow path

For a nonzero request, `ra_alloc` normalizes alignment zero to `_Alignof(max_align_t)` and rejects non-power-of-two explicit alignments. It computes the aligned absolute cursor, converts it to an offset from the chunk base, and checks the request with subtraction (`size <= capacity - offset`) so the capacity test does not overflow an end-pointer expression.

On success it updates the chunk offset and region statistics and returns the aligned address. The successful path uses ordinary integer arithmetic and a few loads/stores. It does not acquire a lock, call the kernel, or allocate metadata.

If the current chunk cannot fit, the slow path scans later retained chunks. Each candidate is logically reset before use. If no retained chunk fits, the allocator requests a new mapping whose capacity is at least the configured chunk size and large enough for the request plus worst-case alignment padding. The capacity limit is checked before mapping. Mapping or capacity failure returns `NULL` without advancing the allocation cursor.

This design optimizes the common warm path, not the growth path. The linked-list search is proportional to the number of retained chunks when a burst moves beyond the current chunk. That cost is acceptable for the expected small chunk counts but should be profiled for very fragmented growth histories.

## 4. Reset, marks, rewind and pooling

`ra_reset` resets the first chunk, points the current cursor back to it, clears logical used/allocation counters and active mark ancestry, and increments a generation. Later chunks are left untouched until the next allocation reaches them; they are reset lazily. This makes reset constant-time with respect to chunk count.

`ra_mark` appends a snapshot to a geometrically grown array of active marks. The array capacity is retained and reused, so ordinary mark/rewind/reset loops do not allocate one record per mark or grow memory with the number of cycles. Repeated marks at the same top-of-stack position reuse that entry. Each new entry receives a monotonic ID; its opaque marker carries the stack index and ID. `ra_rewind` validates both in O(1), restores the snapshot and truncates the active stack above it. A new mark reusing a truncated slot receives a different ID, so stale descendant markers remain invalid. `ra_reset` empties the active stack but retains capacity. Mark creation can fail only when the stack needs to grow and its `realloc` fails, in which case an invalid marker is returned.

The retained chunk list acts as a region-local chunk pool. It avoids repeated `mmap`/`munmap` operations when a workload repeatedly allocates a burst, rewinds or resets, and allocates a similar burst again. The cost is retained memory until `ra_destroy`.

## 5. Pre-faulting and huge pages

Pre-faulting writes one byte per operating-system page, plus the final byte of the mapping. It is available as a creation flag and as `ra_prefault`, which touches all existing chunks and enables touching on future growth. This moves first-write page faults into warm-up. It can also increase startup time and resident memory, so it is opt-in.

Huge-page mode attempts explicit Linux hugetlb mappings using 2 MiB pages when the chunk capacity is a multiple of 2 MiB. Best-effort mode falls back to normal anonymous pages when hugetlb allocation is unavailable. Required mode fails instead of falling back. This is distinct from Transparent Huge Pages. The host used for the current smoke tests had no configured hugetlb pool, so actual huge-page acquisition was not demonstrated; only the fallback behavior was exercised.

## 6. Optional placement and lifetime policies

The brief describes four additional capabilities. Their exact official signatures were unavailable, so this project implements them in a separate provisional header, `region_alloc_ext.h`, rather than pretending to know the official ABI.

### 6.1 Hot/cold segregation

`ra_alloc_hint` directs hot and cold objects to independent region streams. This prevents cold allocations from consuming the same sequential stream as hot objects and gives callers control over placement. The allocator does not classify objects automatically; the caller supplies the hint. The policy is useful only when the caller's classification is meaningful.

### 6.2 Co-location groups

`ra_alloc_group` maintains a separate region stream for each group identifier. Objects allocated with the same identifier are placed sequentially in that group's stream. This makes within-group adjacency likely and avoids interleaving allocations from unrelated groups. It cannot guarantee that an entire group fits in one cache line or physical page; group streams can grow across chunks.

### 6.3 Epoch rotation

The advanced context owns a ring of region slots. `ra_epoch_alloc` uses the current slot. `ra_epoch_rotate` advances to the next slot and resets it before reuse. The logical rotation operation is constant-time, and old mappings remain available for future cycles. This suits streaming pipelines with a bounded number of in-flight batches. The caller must not retain pointers into a slot after that slot is rotated back into service.

### 6.4 LIFO free-list reuse

The optional free-list interface is intentionally separate from region allocation. Each reusable block has side metadata describing its raw allocation, aligned user pointer, size and alignment. Freeing pushes it onto a singly linked stack. Allocation scans from the stack top and takes the first block that satisfies the requested size and alignment, implementing most-recently-freed-first preference among fitting blocks. If no block fits, it allocates a new backing block.

This policy is not the bump-pointer fast path: it uses metadata and may scan the free list. It supports individual free/reuse only for pointers returned by `ra_alloc_reusable`; arbitrary pointers returned by `ra_alloc` cannot be individually freed. Double frees and foreign pointers are rejected. The advanced context releases both active and cached blocks at destruction.

## 7. Tests and correctness evidence

The local test executable now contains 16 groups: lifecycle, alignment, growth and capacity limits, marks/rewind, reset reuse, prefaulting at creation and growth, explicit prefaulting, prefault data preservation, small max-capacity handling, discarded-mark branch rejection, mark-stack reuse over 200,000 iterations, conditional required-huge-page large growth, huge-page best-effort fallback, retained chunk reuse, optional policy behavior and invalid inputs. The optional policy tests verify hot/cold stream separation, repeated group allocation, epoch slot rotation, and LIFO reuse of a recently freed fitting block.

The local test executable currently contains 16 groups. The stale-mark regression allocates again after rewinding to the earlier mark before attempting the discarded mark. The mark-stack regression runs 200,000 mark/allocate/rewind iterations with periodic resets. A conditional required-huge-page growth regression requests an object larger than the default chunk and verifies rounded 2 MiB mappings when the host has a reserved hugetlb pool. The new 16th test group has not yet been run in this update.

- GCC Release build and CTest;
- GCC AddressSanitizer + UndefinedBehaviorSanitizer build and CTest;
- Clang Release build and CTest.

These results apply to the local tests only. They do not substitute for the official 23-test conformance suite, which was not supplied. In particular, official marker validation, exact stats semantics, ABI details and optional-feature contracts still need to be checked against the official API document.

## 8. Benchmark methodology and results

`benchmarks/alloc_bench.c` measures per-operation latency using `CLOCK_MONOTONIC`. It reports mean, p50, p99, p99.9 and max for:

- fixed 16-, 64- and 256-byte allocations;
- mixed sizes and alignments;
- bursts of 64 allocations followed by rewind;
- linked-list traversal after building the list with Arenix or libc `malloc`;
- hot/cold hint allocation;
- allocation distributed over four co-location groups;
- epoch allocation with periodic rotation;
- reusable allocation/free cycles.

The included CSV is a 10,000-sample smoke run for the allocation and optional-policy workloads (the traversal and burst tests use their own sample counts). The included PNG files plot the measured means. The values are not controlled performance claims: every operation includes clock-read overhead, and scheduler activity, frequency scaling, page state and container contention affect the results. The allocator and libc comparison is only included for basic allocations and linked traversal; it is not a comparison against jemalloc, mimalloc, `std::pmr` or the assignment reference allocator.

The benchmark does not yet gather hardware cache/TLB counters, minor/major fault counts, system-call counts or memory-overhead ratios. Those should be measured on the target host with the official benchmarking framework. In particular, an allocation microbenchmark does not establish that the resulting data structures have better application-level locality; linked traversal is included as a first workload-level check, but tree/hash-map and order-book workloads remain to be added.

## 9. Limitations and next steps

1. Obtain the official `region_alloc.h`, `API_SPEC.md` and conformance package. Reconcile signatures and semantics before submission.
2. Run the official 23 tests in both standard and sanitizer configurations.
3. Re-run benchmark workloads on target hardware, add tree/hash-map and order-book workloads, and collect hardware counters, page faults, system calls and memory overhead.
4. Verify actual hugetlb allocation on a host with a configured 2 MiB hugetlb pool.
5. Export complete, unedited AI conversation histories and declare any inline code-completion tools. The disclosure file is not a substitute for these exports.
6. The project is now hosted at `https://github.com/rohitmco/Arenix` on `main`. Its Git history begins with the repository's actual initialization and subsequent commits; no earlier history is claimed.
7. Record the demonstration video separately; it is intentionally excluded from this package at the user's request.

## References

- Berger, Zorn and McKinley, “Reconsidering Custom Memory Allocation,” OOPSLA 2002.
- Berger, Zorn and McKinley, “Composing High-Performance Memory Allocators,” PLDI 2001.
- Tofte and Talpin, “Region-Based Memory Management,” Information and Computation, 1997.
- Leijen, Zorn and de Moura, “Mimalloc: Free List Sharding in Action,” APLAS 2019.
- Drepper, “What Every Programmer Should Know About Memory,” 2007.
