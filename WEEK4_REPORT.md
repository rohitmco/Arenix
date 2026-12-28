# Arenix Week 3–4 completion report — 28 December 2026

## Implemented in this pass

- Added a separate optional policy API (`include/region_alloc_ext.h`).
- Hot/cold placement uses independent region streams (`RA_CAP_HINTS`).
- Co-location groups use one sequential region stream per group (`RA_CAP_GROUPS`).
- Epoch rotation uses a ring of retained regions and resets the next slot on rotation (`RA_CAP_EPOCHS`).
- LIFO free-list reuse uses side metadata, size/alignment fit checks and foreign/double-free rejection (`RA_CAP_FREE`).
- Extended the benchmark with hot/cold, four-group, epoch-rotation and free-list workloads.
- Added a full local API description, revised design report, benchmark CSV and two plots.

## Local verification

- GCC Release build and CTest: passed.
- GCC ASan + UBSan build and CTest: passed.
- Clang Release build and CTest: passed.
- Local test executable: 14 groups in the previously verified snapshot; latest branch adds a stale-mark branch regression and a conditional large required-huge-page growth test (15 groups total), which still need a fresh local rerun.
- Benchmark smoke run: `./build/arenix_bench 10000`; raw results in `benchmark-results.csv`.

## Evidence limits

- The official header, API specification and 23-test harness were not present in the supplied Library files. Local interfaces are provisional; official ABI compatibility and official conformance are unverified.
- The optional API signatures were designed locally from the feature descriptions. They must be mapped to official signatures if those are different.
- The benchmark is a single shared-container run. It reports latency distributions including max but does not gather hardware cache/TLB counters, faults, system calls or memory overhead. It is not a controlled performance claim.
- Only libc `malloc` is included as a basic baseline. jemalloc, mimalloc, `std::pmr`, the reference allocator and official workload suite remain outstanding.
- Actual 2 MiB hugetlb allocation could not be tested on the host because no huge pages were reserved; fallback was tested.
- No video is included, per user request.
- The previous artifact had no authentic Git history. The current work must not fabricate historical commits. New commits can only document work from the point Git is initialized.
- Complete, unedited AI chat exports are not included; the student must export and attach them before submission.
