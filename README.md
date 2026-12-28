# Arenix — cache-aware region allocator

## Project status (28 December 2026)

This is a **provisional C11 implementation** based on the supplied Arenix assignment brief. The official `region_alloc.h`, `API_SPEC.md`, and 23-test conformance package from the Project Drive were not supplied. The header and `API_SPEC.md` in this repository were authored locally; compatibility with the ACM harness is therefore **unverified**.

## Implemented

- C11 static library target named `region_alloc`.
- Aligned bump-pointer allocation fast path, chunk growth and maximum retained-capacity limit.
- Region reset, opaque marks, rewind, statistics and retained chunk reuse.
- Optional pre-faulting at creation/growth and via `ra_prefault`.
- Best-effort Linux 2 MiB hugetlb mappings, with optional required mode and ordinary-page fallback.
- Local correctness tests, GCC/Clang build support, ASan/UBSan option.
- Microbenchmarks for fixed-size and mixed allocation, burst/rewind, and linked-list traversal, with CSV output and a plot.

Only `RA_CAP_PREFAULT` and `RA_CAP_HUGEPAGES` are advertised. Hot/cold hints, co-location groups, epoch rotation and individual free-list reuse are **not implemented** because the official API signatures and detailed contracts were unavailable. Do not infer support for them from the assignment feature descriptions alone.

## Build and test

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
ctest --test-dir build --output-on-failure

cmake -S . -B build-asan -DCMAKE_BUILD_TYPE=Debug -DARENIX_ENABLE_SANITIZERS=ON
cmake --build build-asan --parallel
ctest --test-dir build-asan --output-on-failure
```

The sanitizer option respects compiler flags and is intended for GCC or Clang on Linux x86-64.

## Benchmark

```sh
./build/arenix_bench 100000 > benchmark-results.csv
```

The benchmark reports mean, p50, p99 and p99.9 latency samples for allocator calls, a burst/rewind workload, and linked-list traversal. The included `benchmark-results.csv` and `benchmark-mean-latency.png` are a single run in a shared container, not controlled hardware measurements and not a claim of superiority. Re-run on the target machine, repeat runs, record compiler/CPU/kernel, and compare against the assignment's full baseline set before drawing conclusions.

## Known limitations / submission blockers

1. The provisional interface must be reconciled with the official header and `API_SPEC.md`; the official 23-test harness has not been run.
2. Hot/cold hints, co-location groups, epochs and free-list reuse are not implemented.
3. Actual huge-page allocation was not demonstrated on this host; best-effort fallback was tested.
4. Benchmarks are preliminary and do not include hardware counters or the full official workload/baseline matrix.
5. A video demonstration has not been recorded.
6. The assignment requires a complete, unedited export of every AI conversation and disclosure of code-completion tools. `ai_logs/README.md` is only a reminder/disclosure stub; attach the required exports before submission.
7. The assignment requires meaningful Git commits throughout the work. This working directory does not contain the required authentic development history. Do not fabricate historical commits; initialize/use Git for subsequent work and disclose the limitation.

See `API_SPEC.md`, `DESIGN.md`, and `WEEK4_REPORT.md` for detailed semantics and evidence.
