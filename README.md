<p align="center">
  <img src="src/CiOpt_Logo1.png" alt="CiOpt logo" width="120" />
</p>

<h1 align="center">CiOpt</h1>
<p align="center"><b>Find slow and unsafe C code without running it</b></p>

<p align="center">
  <a href="https://github.com/asifahamed-ece/ciopt/actions/workflows/build.yml"><img src="https://github.com/asifahamed-ece/ciopt/actions/workflows/build.yml/badge.svg?branch=main" alt="Build status" /></a>
  <img src="https://img.shields.io/badge/version-0.4.0-blue" alt="Version 0.4.0" />
  <a href="https://marketplace.visualstudio.com/items?itemName=asifahamed-ece.ciopt-core"><img src="https://img.shields.io/badge/VS%20Code-Extension-007ACC" alt="VS Code extension" /></a>
  <img src="https://img.shields.io/badge/platform-Linux%20%7C%20macOS%20%7C%20Windows-0078D6" alt="Linux, macOS and Windows" />
  <a href="LICENSE"><img src="https://img.shields.io/badge/license-MIT-green" alt="MIT license" /></a>
</p>

<p align="center">
  <a href="#install">Install</a> ·
  <a href="#what-ciopt-detects">What it detects</a> ·
  <a href="#cli-reference">CLI</a> ·
  <a href="#use-in-ci">CI</a> ·
  <a href="#c-api">C API</a> ·
  <a href="#limits">Limits</a> ·
  <a href="CONTRIBUTING.md">Contributing</a>
</p>

CiOpt reads C source files and finds mistakes that are easy to make in embedded C: calls that are not allowed in an interrupt, FreeRTOS tasks that return, and loops that wait for a variable without `volatile`. It also estimates the Big-O time complexity of every function, and points out slow or unsafe patterns and unreachable code. It is made for people learning embedded C, and works on any C code. It does not compile or run your code, so it needs no build setup or include paths.

Use it in the terminal, in VS Code, in CI, or from your own C program.

## Example

Given this file, `log.c`:

```c
#include <string.h>

void build_line(char *out, const char **words, int count)
{
    out[0] = '\0';
    for (int i = 0; i < count; i++)
        strcat(out, words[i]);
}
```

`./ciopt analyze log.c -v` reports:

```
  [CRITICAL] build_line (L3-8) -> O(n^2)
    - O(n) -> strcat() call: O(n)
    - O(n^2) -> For loop at line 6: O(n) passes, O(n^2) in total
    [!] Anti-Pattern: strcat_in_loop (L7): strcat() inside loop - O(n^2) string concatenation
        Suggestion: Keep a pointer to the end of the string and append there.
```

## Install

### VS Code

Search for **CiOpt** in the Extensions panel, or [open it in the Marketplace](https://marketplace.visualstudio.com/items?itemName=asifahamed-ece.ciopt-core). Then right-click in a C file and choose **CiOpt-Core: Analyze This File**. Findings are underlined in the code and listed in the Problems panel; turn on `ciopt-core.analyzeOnSave` to update them on every save. See the [extension README](ciopt-core/README.md).

<p align="center">
  <img src="ciopt-core/images/CiOpt_Warn_Suggestion.png" alt="CiOpt report in VS Code with the most serious functions first" width="75%" />
</p>

### Command line

Download the ready-made program for your system. There is nothing else to install.

| System | Program |
|---|---|
| Linux, x64 | [ciopt-linux-x64](https://github.com/asifahamed-ece/ciopt/releases/latest/download/ciopt-linux-x64) |
| Linux, ARM64 | [ciopt-linux-arm64](https://github.com/asifahamed-ece/ciopt/releases/latest/download/ciopt-linux-arm64) |
| macOS, Apple Silicon | [ciopt-darwin-arm64](https://github.com/asifahamed-ece/ciopt/releases/latest/download/ciopt-darwin-arm64) |
| macOS, Intel | [ciopt-darwin-x64](https://github.com/asifahamed-ece/ciopt/releases/latest/download/ciopt-darwin-x64) |
| Windows, x64 | [ciopt-win32-x64.exe](https://github.com/asifahamed-ece/ciopt/releases/latest/download/ciopt-win32-x64.exe) |

On Linux or macOS, make it runnable first. For example, on Linux x64:

```bash
curl -Lo ciopt https://github.com/asifahamed-ece/ciopt/releases/latest/download/ciopt-linux-x64
chmod +x ciopt
./ciopt analyze your_file.c -v
```

The programs are not signed by a registered developer, so Windows or macOS may warn you the first time you open one. You can check your download against [SHA256SUMS](https://github.com/asifahamed-ece/ciopt/releases/latest/download/SHA256SUMS), or build CiOpt yourself.

### Build from source

You need Git, GNU Make and a C11 compiler (GCC, Clang or MinGW-w64). Everything else is included.

```bash
git clone https://github.com/asifahamed-ece/ciopt.git
cd ciopt
make
./ciopt analyze examples/ -v
```

Or build with CMake 3.12 or newer:

```bash
cmake -B build-cmake -DCMAKE_BUILD_TYPE=Release
cmake --build build-cmake
```

Every change is built and tested on Linux, macOS and Windows.

## What CiOpt Detects

### Complexity

A function strictly worse than `--threshold` is reported as a `complexity` finding.

| Class | Typical cause |
|---|---|
| `O(1)` | No loops, or loops with a fixed number of passes |
| `O(log n)` | Halving or doubling: binary search, `n /= 2` |
| `O(n)` | One pass over the data |
| `O(n log n)` | `qsort`, merge sort, a binary search per element |
| `O(n^2)`, `O(n^3)`, `O(n^k)` | Nested loops, or a linear call such as `strlen` inside a loop |
| `O(2^n)`, `O(n!)` | Branching recursion, backtracking |
| `Unknown` | CiOpt could not work it out and says so |

Calls to other functions in the same file are followed, so a loop that calls a linear helper is reported as `O(n^2)`. Every result has a confidence value, shown in the JSON output.

### Patterns

| Name | Problem |
|---|---|
| `strcat_in_loop` | Appending with `strcat`/`strncat` scans the whole string every time |
| `strlen_in_loop_condition` | The length is worked out again on every pass |
| `realloc_in_loop` | Growing a buffer on every pass may copy it every time |
| `unsafe_gets` | `gets()` cannot limit how much it writes |

CiOpt also warns about recursion with no path that ends it, and recursion that solves the same subproblems repeatedly.

### Interrupts and FreeRTOS

| Name | Severity | Problem |
|---|---|---|
| `isr_unsafe_call` | critical | A FreeRTOS or CMSIS-RTOS2 call in an interrupt that needs its `FromISR` version or is never allowed there |
| `isr_mutex` | critical | A mutex taken or given in an interrupt |
| `isr_slow_call` | warning | `HAL_Delay`, `printf`, `malloc`, `ESP_LOGI` and similar in an interrupt |
| `blocking_in_critical` | critical | A call that waits between `taskENTER_CRITICAL` and `taskEXIT_CRITICAL`, or the `portENTER_CRITICAL` pair |
| `task_returns` | critical | A function passed to `xTaskCreate` or a similar call that can return |
| `missing_volatile` | warning | A loop waits for a variable that an interrupt changes, but the variable is not `volatile`, so the compiler may read it only once |

The three `isr_` rules follow calls from a handler to other functions, also in other files of the same run, and the report shows the path:

```
Call path: EXTI0_IRQHandler (stm32_it.c) -> log_event (log.c) -> printf
```

`task_returns` also checks tasks that another file starts, and `missing_volatile` also finds a loop in one file that waits for an interrupt in another. So analyze the whole project at once, for example `ciopt analyze Core Drivers`. CiOpt treats these as interrupt handlers:

- Names ending in `_IRQHandler`, and `SysTick_Handler`, `PendSV_Handler` and `SVC_Handler`
- STM32 HAL callbacks (`HAL_*Callback`), except a few Ethernet and UART abort callbacks that can also run in a task
- Functions defined with `ISR(...)` or an `interrupt` attribute
- Functions passed to `gpio_isr_handler_add`, `gpio_isr_register`, `esp_intr_alloc`, `esp_intr_alloc_intrstatus`, `attachInterrupt`, `irq_set_exclusive_handler` or `irq_add_shared_handler`
- Names listed under `isr_handlers` in the [configuration file](#configuration-file)

`IRAM_ATTR` alone does not make a function a handler, and neither does being a FreeRTOS or `esp_timer` timer callback.

CiOpt reports only what the code itself shows to be a mistake, so some real mistakes are missed:

- **Other files.** A call to another file is followed only if exactly one file of the run defines that function and no file has a macro of that name. If you analyze several projects or boards at once, many names exist more than once, so analyze them one at a time. `blocking_in_critical` and the complexity look at one file only, and VS Code analyzes only the open file. Calls through function pointers are not followed.
- **Code that asks where it runs.** Nothing is reported under a test such as `xPortInIsrContext()`, `xPortIsInsideInterrupt()` or `__get_IPSR()`, or after one that returns. This also works when the test is in a macro.
- **Helpers with arguments.** When a condition in a helper depends on one of its parameters, the calls it decides about are not reported. After `if (!wait) return;` that is the rest of the helper.
- **Waiting times.** Where a timeout of 0 would be fine, a call is reported only if the timeout is certainly not 0: a nonzero number, `portMAX_DELAY`, `osWaitForever`, `pdMS_TO_TICKS()` of a nonzero number, or a macro of the file that is one of these.
- **Macros.** A macro defined in the same file is followed if it is just one call or another name. Otherwise the calls in it are not reported. The same goes for a macro that the file defines more than once with different contents, as in `#if` and `#else`.
- **Conditional code.** Inside a function, both sides of `#if` are checked, except `#if 0` and `#if NAME` where the file defines `NAME` as 0. Code that is compiled only in some builds can therefore be reported.
- **Tasks.** `task_returns` is silent when the task calls something that may never return, such as a function pointer or an unknown macro. It is also silent when a task without a loop ends by calling a function of another file, even one of the same run, unless that is a well-known one such as `printf` or `xQueueSend`.
- **Missing `volatile`.** Only variables at file scope of a plain number type are checked, such as `bool`, `uint8_t`, `unsigned long` or `BaseType_t`. The interrupt must write the variable directly or in a function that only interrupts in the file call, and the file must not take its address. Nothing is reported if the loop contains a call, a macro call or inline assembly, for example `__WFI()`, or tests the variable with `if`.

### Unreachable code

Statements after `return`, `break`, `continue`, `goto`, `exit()` or a loop that never ends. The name of this finding is `unreachable`. A function that CiOpt could not parse completely is not checked.

## Silence a Finding

Name the rule in a comment on the line of the finding, or on a line of its own just above:

```c
gets(line);  // ciopt-ignore: unsafe_gets -- test tool, trusted input

/* ciopt-ignore: realloc_in_loop */
buffer = realloc(buffer, size + 1);
```

Put the comment on the line where the call starts. A comment above the code may be followed by more comment lines, but not by a blank line.

`ciopt-ignore` must come first in the comment. The rule name is required; separate several with commas, all on one line. Any text after them is ignored. `-` and `_` are the same.

A silenced finding is left out of the reports and does not affect the exit code. The complexity of a function cannot be silenced; use `--threshold` for that.

## CLI Reference

```
ciopt analyze [options] <path>...
ciopt version
ciopt --help
```

Each `<path>` is a C file or a directory. Give any number of them. A file reached more than once is analyzed once, and paths in reports stay as they were given. Directories are searched recursively for `.c` and `.h` files, skipping linked directories and folders such as `.git` and `build`. One unreadable path fails the run and names the path.

| Option | Meaning |
|---|---|
| `--format`, `-f` | `terminal` (default), `html`, `json` or `sarif` |
| `--output`, `-o` | Write the report to this file. HTML defaults to `ciopt_report.html` |
| `--verbose`, `-v` | Explain each result |
| `--threshold` | Worst acceptable class, for example `"O(n)"`. Default `"O(n^2)"`. `O(n²)` works too |
| `--config` | Read settings from this [configuration file](#configuration-file) |
| `--baseline` | Hide the findings saved in this file |
| `--write-baseline` | Save all findings to this file and exit with 0 |

### Configuration file

CiOpt reads the file given with `--config`. Without that option it reads `.ciopt.conf` in the current directory, if there is one.

```
# A comment needs its own line
isr_handlers = my_uart_isr, board_tick
isr_unsafe_calls = my_blocking_log
disable = isr_slow_call
exclude_dirs = Drivers, Middlewares
threshold = O(n^2)
```

| Key | Meaning |
|---|---|
| `isr_handlers` | More functions to treat as interrupt handlers |
| `isr_unsafe_calls` | More functions that must not be called in an interrupt |
| `disable` | Rules that report nothing |
| `exclude_dirs` | More folder names to skip; names only, not paths |
| `threshold` | Same as `--threshold`, which wins over the file |

Lists are added to the defaults, and a key may be repeated. A mistake in the file stops the analysis with exit code 1 and a message that names the line.

### Exit codes

| Code | Meaning |
|---|---|
| `0` | Nothing critical, and nothing worse than the threshold |
| `1` | Analysis failed: bad option or configuration file, unreadable path, no C files, bad baseline file, or the report could not be written |
| `2` | A function is worse than the threshold or has a critical pattern |

A result of `Unknown` does not count as exceeding the threshold. Colours are only used in a terminal, and not when `NO_COLOR` is set. `--write-baseline` exits with 0 after saving, even when findings are present.

### Starting with an existing project

An older codebase can have many findings from the start. Save them once so only new findings fail a check:

```bash
ciopt analyze src --write-baseline ciopt.baseline
git add ciopt.baseline
```

`--write-baseline` writes every finding of this run to the file and exits with 0. Commit the file. After that, hide those findings with `--baseline`:

```bash
ciopt analyze src --baseline ciopt.baseline
```

Only findings that are not in the baseline are shown and counted for severity, totals and the exit code. Every report says how many findings were hidden.

The baseline is plain text, sorted, with one finding for each line, so changes are easy to read in a diff. A fingerprint does not include the line number, line endings or spaces, so lines moving or indentation changing does not make a finding new. A renamed function is a new finding. Equal findings are counted: if a finding appears twice, the baseline hides two and a third is new. The paths in the file are relative to the baseline file and always use `/`. A complexity finding is saved with its class: a function that gets worse is new again, and one that gets better stays hidden.

Update the baseline after fixing or accepting changes by using both options together:

```bash
ciopt analyze src --baseline ciopt.baseline --write-baseline ciopt.baseline
```

The old findings stay hidden in the report, while the new file holds every finding present now. A baseline that is missing or cannot be understood stops the run with exit code 1. The report, the baseline and the analyzed sources are not allowed to overwrite each other.

## Output Formats

**Terminal** is shown [above](#example). **HTML** is a single file you can open or share:

<p align="center">
  <img src="src/CiOpt_HTML_Report.png" alt="HTML report listing each function with its complexity" width="75%" />
</p>

**JSON** contains everything CiOpt found (shortened here). `hidden_by_baseline` is the number of findings hidden by the baseline, and each function has `exceeds_threshold`, true when its complexity is worse than the threshold. `Unknown` and a hidden complexity result are false.

```json
{
  "tool": "CiOpt",
  "total_functions": 1,
  "worst_complexity": "O(n^2)",
  "total_issues": 1,
  "hidden_by_baseline": 0,
  "files": [
    {
      "path": "log.c",
      "parse_errors": [],
      "functions": [
        {
          "name": "build_line",
          "lineno": 3,
          "end_lineno": 8,
          "complexity": "O(n^2)",
          "confidence": 0.85,
          "explanations": [{"source": "loop", "complexity": "O(n^2)", "lineno": 6, "description": "..."}],
          "warnings": [],
          "anti_patterns": [{"name": "strcat_in_loop", "severity": "critical", "lineno": 7, "end_lineno": 7, "description": "...", "suggestion": "..."}],
          "dead_code": [],
          "exceeds_threshold": false,
          "severity": "critical"
        }
      ]
    }
  ]
}
```

**SARIF** (`--format sarif`) is a SARIF 2.1.0 file for GitHub code scanning. It goes to standard output or to `--output`. There is one result for each named finding, each piece of unreachable code, and each function over the threshold (rule `complexity`). Critical findings are `error`, warnings are `warning`, and anything else is `note`; errors come before warnings and notes. Paths are relative to the current directory, percent-encoded and use `%SRCROOT%`; a file outside the current directory gets an absolute `file://` URI. The call path is part of the message, and `partialFingerprints` holds the baseline fingerprint and a number that tells equal findings apart. Parse errors are notifications of the run, not results. Findings silenced by `ciopt-ignore` or hidden by the baseline do not appear. An empty result is still a valid file. The number of findings hidden by the baseline is in the run and invocation properties.

## Use in CI

### GitHub Actions

The action downloads a released CiOpt program and checks it against the published checksums. This example also shows the findings under **Security > Code scanning** and on pull requests:

```yaml
# .github/workflows/ciopt.yml
name: CiOpt
on: [push, pull_request]

jobs:
  ciopt:
    runs-on: ubuntu-latest
    permissions:
      contents: read
      security-events: write    # only for the upload
    steps:
      - uses: actions/checkout@v7
      - uses: asifahamed-ece/ciopt@v0.4.0
        id: ciopt
        with:
          paths: src
          sarif-file: ciopt.sarif
      - uses: github/codeql-action/upload-sarif@v4
        if: always() && steps.ciopt.outputs.sarif-file
        with:
          sarif_file: ${{ steps.ciopt.outputs.sarif-file }}
```

| Input | What it does |
|---|---|
| `paths` | Files and directories to analyze, one on each line (default: `.`). More than one needs CiOpt 0.4.0 |
| `version` | CiOpt release to use, such as `0.4.0` (default: `latest`) |
| `threshold` | Worst acceptable complexity |
| `config` | Configuration file. Needs CiOpt 0.4.0 |
| `baseline` | [Baseline file](#starting-with-an-existing-project) with findings to hide. Needs CiOpt 0.4.0 |
| `sarif-file` | Also write a SARIF report to this file. Needs CiOpt 0.4.0 |
| `fail-on-findings` | Fail when CiOpt exits with 2 (default: `true`). A failed analysis always fails |

The outputs are `exit-code` and `sarif-file`.

### pre-commit

```yaml
# .pre-commit-config.yaml
repos:
  - repo: https://github.com/asifahamed-ece/ciopt
    rev: v0.4.0
    hooks:
      - id: ciopt
```

It checks the C files of each commit. CiOpt is built the first time, so gcc and make must be installed. Linux and macOS only.

## C API

```c
#include <stdio.h>
#include "ciopt/api.h"

int main(void)
{
    AnalysisReport *report = ciopt_analyze("program.c", NULL);  /* NULL: default settings */
    if (!report) return 1;

    for (size_t f = 0; f < report->files_count; f++) {
        FileReport *file = report->files[f];
        for (size_t i = 0; i < file->functions_count; i++) {
            FunctionReport *func = file->functions[i];
            printf("%s:%d %s %s\n", file->filepath, func->lineno, func->name,
                   complexity_class_to_string(func->complexity->estimated_complexity));
        }
    }

    analysis_report_free(report);
    return 0;
}
```

| Function | Description |
|---|---|
| `ciopt_analyze(path, config)` | Analyze a file or directory |
| `ciopt_analyze_source(source, filename, config)` | Analyze C code held in a string |
| `analysis_report_free(report)` | Free a report |
| `config_create_default()`, `config_free(config)` | Create and free settings; see `src/ciopt/config.h` |
| `config_load_file(config, path, error, error_size)` | Add the settings of a configuration file |

## Limits

- Different sizes (`n`, `m`, a string's length) are all treated as `n`, and a cost with no class of its own is rounded up: `n^2 log n` is shown as `O(n^3)`.
- Functions in other files, function pointers and unknown library calls are assumed to be `O(1)`.
- The preprocessor is not run. Both sides of `#if` are read, and loops hidden in macros are not seen.
- Loops built from `goto` are reported as `Unknown`.
- Loops that wait for hardware or run forever are not counted; `-v` says where this happens.
- Big-O says how cost grows, not how long code takes.
- C++ is not supported. This includes Arduino sketches (`.ino`).

## Contributing

Bug reports, wrong results and new detectors are welcome. [CONTRIBUTING.md](CONTRIBUTING.md) explains how CiOpt works inside, how to build and test it, and how to add a test case. Please also read the [Code of Conduct](CODE_OF_CONDUCT.md). Changes in each version are in the [changelog](CHANGELOG.md).

## Credits

Developed by [Asif Ahamed](https://github.com/asifahamed-ece).

- [FiOpt](https://github.com/ahamedfaisal-dot/fiops) by [Ahamed Faisal](https://github.com/ahamedfaisal-dot), the Python complexity analyzer that inspired CiOpt
- [Tree-sitter](https://tree-sitter.github.io/), the parser CiOpt is built on

## License

[MIT](LICENSE) © 2026 Asif Ahamed. The licenses of included code are in the [third-party notices](THIRD_PARTY_NOTICES.txt).
