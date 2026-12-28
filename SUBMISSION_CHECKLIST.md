# Submission checklist

| Deliverable | State |
|---|---|
| C11 static library target `region_alloc` | Implemented locally |
| Core region allocation, reset, mark/rewind, growth, stats, chunk reuse | Implemented locally |
| Optional hints, groups, epochs, free-list, huge pages, prefault | Implemented through provisional local interfaces |
| Local tests | 15 test groups are present; prior baseline reported 14 groups passing, rerun after latest regression additions required |
| GCC Release build | Passed |
| GCC ASan/UBSan build | Passed |
| Clang Release build | Passed |
| Benchmark CSV and plots | Included; single smoke run, not a controlled evaluation |
| 3–6 page design report | Included |
| AI disclosure | Included; complete exports still need attaching |
| Official API and 23-test conformance | Blocked: official header/spec/harness not supplied |
| Official benchmark framework and baseline matrix | Not run; framework and baseline tools not supplied |
| GitHub repository URL | https://github.com/rohitmco/Arenix (main branch pushed) |
| Video | Intentionally omitted at user's request |

The local regression tests now cover stale mark branch rejection and conditionally exercise large required-huge-page growth when the host has reserved hugetlb pages. Re-run GCC, Clang and ASan/UBSan configurations after these latest changes. Before submission, obtain the official `region_alloc.h`, `API_SPEC.md` and conformance package, reconcile both local headers to the official API without changing its contract, run the official tests in normal and sanitizer builds, and export complete unedited AI conversation histories. The project is already pushed to `https://github.com/rohitmco/Arenix` on `main`. Rename the project root to the required enrollment-number directory if the submission portal requires that exact name.
