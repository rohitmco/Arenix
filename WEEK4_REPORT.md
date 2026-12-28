# Arenix Week 3–4 progress report (28 December 2026)

## Work completed in this pass

- Expanded the benchmark from a single allocation loop to fixed-size (16/64/256 B), mixed-size/alignment, burst-and-rewind, and linked-list traversal workloads.
- Added CSV output with mean, p50, p99 and p99.9 latency samples.
- Added a plot of mean fixed/mixed allocation latency.
- Rewrote the README and design notes to describe actual behavior and clearly separate implemented features from missing ones.
- Re-ran local GCC Release, GCC ASan/UBSan, and Clang Release builds and tests.

## Local verification

- GCC Release: build and CTest passed.
- GCC ASan/UBSan: build and CTest passed.
- Clang Release: build and CTest passed.
- Local test executable: 10 test groups.
- Benchmark smoke run: `./build/arenix_bench 10000`; raw output is in `benchmark-results.csv` and the plot is `benchmark-mean-latency.png`.

## Interpretation

The benchmark uses a shared container and takes a clock reading around each operation. It is not a controlled evaluation and should not be used to claim Arenix is faster. Repeated runs on the target machine and the full baseline/hardware-counter matrix are still needed.

## Not completed / submission blockers

- Official API compatibility and official 23-test conformance remain unverified because the Project Drive header, API specification and harness were not supplied.
- Hot/cold hints, co-location groups, epoch rotation and individual free-list reuse are not implemented. Only pre-faulting and huge-page request support are advertised.
- Actual huge-page acquisition was not possible to demonstrate on this host; only normal-page fallback was tested.
- No video was recorded.
- The authentic incremental Git history is absent. Do not manufacture backdated commits.
- Complete unedited AI conversation exports and code-completion disclosure still need to be attached as required by the assignment.

This report intentionally does not label the project submission-ready. The assignment's final deadline is 20 January 2027, so these remaining items should be resolved before submission.
