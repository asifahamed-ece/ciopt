# Changelog

## [0.2.0] - 2026-12-24

### Fixed

- Crashes and memory errors on nested loops, deeply nested code and more than 64 nested loops
- Wrong results for many loops, recursive functions, and loops that call other functions
- Code inside `switch`, `#if` blocks, `extern "C"` and many expressions was ignored
- `--threshold` had no effect on the exit code, and failures were reported as success
- Subdirectories were not searched
- Text from the analyzed project was not escaped in HTML reports

### Added

- JSON reports include anti-patterns, dead code, warnings and parse errors
- `Unknown` is reported when a cost cannot be worked out
- `make test-debug` runs all tests with address and undefined-behaviour checks

### Changed

- **JSON format:** files and functions are lists of objects with `path` and `name` fields, instead of objects keyed by path or name
- **Exit code 2** now means a critical finding or an exceeded threshold; 1 means the analysis failed
- Unknown options and values are errors
- The C headers `loop_detector.h` and `recursion_detector.h` are gone; `complexity_estimator.h` replaces them

## 0.1.0

- First version
