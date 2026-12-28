# Arenix — cache-aware region allocator

Arenix is a single-threaded C11 allocator project implementing a bump-pointer region allocator and a separate optional-policy layer.

> **Compatibility warning:** the official `region_alloc.h`, official `API_SPEC.md`, and official 23-test conformance harness from the Project Drive were not present in the supplied files. `include/region_alloc.h`, `include/region_alloc_ext.h`, and `API_SPEC.md` are therefore provisional local interfaces derived from the assignment brief. Do not claim official conformance until the official files are obtained and this implementation is reconciled with them.

## Implemented features

### Core allocator
- C11 static library target named `region_alloc`.
- Aligned bump-pointer allocation fast path; no locks or system calls on a successful allocation in the current chunk.
- Chunk growth with a maximum retained-capacity limit.
- O(1) logical reset; marker rewind validates an active-stack index and unique ID in O(1), invalidating discarded branches; mark-stack capacity is reused across reset/rewind cycles; chunks are retained and lazily reset for reuse.
- Statistics for retained capacity, current/peak used bytes, allocations, chunks, huge-page chunks and prefaulted chunks.
- Anonymous `mmap` payloads and `munmap` destruction.

### Optional policies
- **Hot/cold segregation:** `ra_alloc_hint` routes hot and cold objects into independent region streams.
- **Co-location groups:** `ra_alloc_group` gives each group its own sequential region stream, keeping allocations within a group adjacent until chunk growth.
- **Epoch rotation:** `ra_epoch_alloc` allocates from the current region in a ring; `ra_epoch_rotate` advances to and resets the next slot.
- **Free-list reuse:** `ra_alloc_reusable` and `ra_free_reusable` implement a LIFO free list with size/alignment checks. This opt-in path uses per-block metadata and is not the bump allocator's fast path.
- **Pre-faulting:** optional at creation/growth or explicitly via `ra_prefault`.
- **Huge pages:** best-effort Linux 2 MiB hugetlb mappings with normal-page fallback; required mode is available through extended config.

The optional-policy signatures are local provisional APIs in `region_alloc_ext.h`; they must be mapped to the official signatures when the Project Drive header becomes available.

## Build and test

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
ctest --test-dir build --output-on-failure

cmake -S . -B build-asan -DCMAKE_BUILD_TYPE=Debug -DARENIX_ENABLE_SANITIZERS=ON
cmake --build build-asan --parallel
ctest --test-dir build-asan --output-on-failure
```

The project is intended for Linux x86-64 and supports GCC and Clang. `CMAKE_C_FLAGS` and `CMAKE_CXX_FLAGS` are not overwritten. The sanitizer option adds ASan/UBSan flags for GCC/Clang.

## Benchmarks

```sh
./build/arenix_bench 100000 > benchmark-results.csv
```

The harness reports mean, p50, p99, p99.9 and max for fixed-size and mixed allocations, burst/rewind, linked-list traversal, hot/cold hints, four co-location groups, epoch allocation/rotation and LIFO free-list reuse. It includes libc `malloc` comparisons for the basic allocation and linked traversal workloads. See `benchmark-results.csv` and the PNG plots.

Results currently included are a single shared-container smoke run. Clock reads, scheduler noise, CPU frequency scaling and host contention affect the measurements. They are not evidence of a universal speedup. The assignment's official benchmark suite, jemalloc, mimalloc, `std::pmr`, reference allocator, perf counters and hardware fault/TLB measurements were not supplied; these comparisons remain outstanding.

## Submission checklist (excluding requested video)

The local suite currently contains 16 test groups, including a 200,000-iteration mark-stack reuse regression. The regression suite includes stale-mark branch invalidation and a conditional required-huge-page large-growth test; the latter runs its success assertions only on hosts with a reserved 2 MiB hugetlb pool.

- [x] CMake static library and local source/tests.
- [x] Local standard, sanitizer and GCC/Clang builds.
- [x] Optional feature implementations and local tests.
- [x] Workload benchmark CSV and plots.
- [x] Design document and AI disclosure.
- [ ] Replace provisional interfaces with the official Project Drive header/specification.
- [ ] Run the official 23-test suite in standard and sanitizer modes.
- [ ] Repeat benchmarks on target hardware and include required baselines/counters.
- [ ] Attach complete, unedited AI chat exports and declare any code-completion tools.
- [x] Establish the GitHub repository and push the project to `https://github.com/rohitmco/Arenix`.
- [ ] Record video (intentionally excluded at the user's request).

See `DESIGN.md`, `API_SPEC.md`, `WEEK2_REPORT.md`, and `WEEK4_REPORT.md` for details and evidence.
