# Changelog

## [0.4.0] - 2026-12-28

### Added

- Checks for interrupt handlers and FreeRTOS tasks in C: `isr_unsafe_call`, `isr_mutex`, `isr_slow_call`, `blocking_in_critical` and `task_returns`. They stay silent when the code does not prove a mistake, for example when what a helper does depends on its arguments
- The three `isr_` rules follow calls into other files of the same run, and see handlers that another file registers. The path names the files
- `task_returns` checks tasks that another file starts, and knows when a function of another file never returns. `missing_volatile` finds loops that wait for an interrupt in another file
- `missing_volatile` warns about a loop that waits for a variable written in an interrupt when the variable is not `volatile`
- `// ciopt-ignore: rule_name` silences a finding
- Settings can be kept in `.ciopt.conf` or a file given with `--config`
- JSON findings have `end_lineno`, and interrupt findings have `call_path`, the way from the handler to the call
- `ciopt analyze` takes any number of files and directories; a file reached twice is analyzed once
- `--format sarif` writes SARIF 2.1.0 for GitHub code scanning
- `--write-baseline FILE` saves the findings of a run, and `--baseline FILE` hides them so an existing project only sees new findings. Equal findings are counted, and every report shows how many were hidden
- JSON functions have `exceeds_threshold`, and JSON reports have `hidden_by_baseline`
- VS Code underlines findings and lists them in the Problems panel. `ciopt-core.analyzeOnSave` updates them when you save
- A GitHub Action that runs a released CiOpt, and a pre-commit hook

### Changed

- **C API:** `AnalysisConfig` has new fields, so programs that use the library must be compiled again

### Fixed

- Code is no longer called unreachable in a function that could not be parsed completely
- The value of a `#define` was not known in files with Windows line endings
- Running out of memory while a file is read or checked is reported instead of giving an incomplete result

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
