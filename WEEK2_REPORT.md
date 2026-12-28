# Arenix — Week 2 implementation report

Date: 28 December 2026

## Delivered

- Optional pre-faulting at region creation and on later chunk growth.
- `ra_prefault()` to touch all retained chunks and enable prefaulting for future chunks.
- Linux 2 MiB hugetlb mapping attempts for chunk capacities that are exact multiples of 2 MiB.
- Best-effort huge-page fallback to ordinary anonymous mappings.
- Required huge-page mode, which fails rather than silently falling back.
- Region-local retained chunk pool; reset and rewind keep mappings and reuse chunks.
- Lazy clearing of later chunk cursors keeps reset and rewind O(1).
- Statistics for huge-page-backed and prefaulted chunk counts.

## Verification performed in this environment

| Configuration | Result |
|---|---:|
| GCC 14.2 Release build | Passed |
| GCC Release tests | 10 test groups passed |
| GCC AddressSanitizer + UBSan build | Passed |
| GCC sanitizer tests | 10 test groups passed |
| Clang 17 Release build | Passed |
| Clang Release tests | 10 test groups passed |
| 1,000,000-allocation smoke benchmark | Completed; one run reported 8.38 ns/allocation |

The benchmark is a single smoke run in a shared container. It is not a controlled
comparison and must not be presented as a performance claim or official result.

## Huge-page environment limitation

The Linux host reports `HugePages_Total: 0` and `HugePages_Free: 0` with a
2 MiB huge-page size. Therefore, this environment cannot demonstrate successful
hugetlb allocation. The best-effort configuration path is tested and falls back
to ordinary pages as designed. Actual huge-page acquisition must be verified on
a Linux host with reserved hugetlb pages.

## Important compatibility limitation

The ACM-provided `region_alloc.h`, `API_SPEC.md`, and official conformance suite
were not supplied. The local API is provisional and self-authored. Passing the
local tests does not establish compatibility with the official harness.
