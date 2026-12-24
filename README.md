<p align="center">
  <img src="https://img.shields.io/badge/version-0.2.0-blue" alt="Version" />
  <a href="https://marketplace.visualstudio.com/items?itemName=asifahamed-ece.ciopt-core" target="_blank">
    <img src="https://img.shields.io/badge/VS%20Code-Extension-007ACC?logo=visualstudiocode&logoColor=white" alt="VS Code Extension" />
  </a>
  <img src="https://img.shields.io/badge/Low%20Level-Coder%20❤️-1A1A2E?logo=c&logoColor=white" alt="Low Level Coder" />
  <img src="https://img.shields.io/badge/11-00599C?logo=c" alt="C11" />
  <img src="https://img.shields.io/badge/license-MIT-green" alt="MIT" />
  <img src="https://img.shields.io/badge/parser-Tree--sitter-blueviolet?logo=github" alt="Tree-sitter" />
  <img src="https://img.shields.io/badge/platform-Linux%20%7C%20macOS%20%7C%20Windows-0078D6" alt="Platform" />
</p>

<p align="center">
  <img src="src/CiOpt_Logo1.png" alt="CiOpt VSCode Extension Logo" width="120" />
</p>

# CiOpt — C Code Complexity Analyzer

> *"Analyze. Detect. Accelerate."*

**Developed by [Asif Ahamed](https://github.com/asifahamed-ece)**

CiOpt reads C source files and estimates the Big-O time complexity of every function. It also points out a few costly or unsafe patterns and unreachable code. It does not compile or run your code, and it needs no build setup or include paths.

```
Source code → Tree-sitter → syntax tree → analysis → report
```

## Quick Start

```bash
git clone https://github.com/asifahamed-ece/ciopt.git
cd ciopt
make
./ciopt analyze examples/ -v
```

Given this file:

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

## Table of Contents

- [What CiOpt Detects](#what-ciopt-detects)
- [Requirements and Building](#requirements-and-building)
- [CLI Reference](#cli-reference)
- [Output Formats](#output-formats)
- [VS Code Extension](#vs-code-extension)
- [Use in CI](#use-in-ci)
- [C API](#c-api)
- [How It Works](#how-it-works)
- [Limits](#limits)
- [Running Tests](#running-tests)
- [Contributing](#contributing)
- [License](#license)

---

## What CiOpt Detects

### Complexity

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

### Unreachable code

Statements after `return`, `break`, `continue`, `goto`, `exit()` or a loop that never ends.

---

## Requirements and Building

- A C11 compiler: GCC, Clang or MinGW-w64
- GNU Make, or CMake 3.12 and newer
- Python 3, only to run the tests

Tree-sitter is included in `vendor/`.

```bash
make                # build ./ciopt
make test           # run all tests
make debug          # build ./ciopt-debug with address and undefined-behaviour checks
make test-debug     # run all tests with those checks
```

With CMake:

```bash
cmake -B build-cmake -DCMAKE_BUILD_TYPE=Release
cmake --build build-cmake
```

Every change is built and tested on Linux, macOS and Windows (MinGW-w64).

---

## CLI Reference

```
ciopt analyze [options] <path>
ciopt version
ciopt --help
```

`<path>` is a C file or a directory. Directories are searched recursively for `.c` and `.h` files, skipping linked directories and folders such as `.git` and `build`.

| Option | Meaning |
|---|---|
| `--format`, `-f` | `terminal` (default), `html` or `json` |
| `--output`, `-o` | Write the report to this file. HTML defaults to `ciopt_report.html` |
| `--verbose`, `-v` | Explain each result |
| `--threshold` | Worst acceptable class, for example `"O(n)"`. Default `"O(n^2)"`. `O(n²)` works too |

### Exit codes

| Code | Meaning |
|---|---|
| `0` | Nothing critical, and nothing worse than the threshold |
| `1` | Analysis failed: bad option, unreadable path, no C files, or the report could not be written |
| `2` | A function is worse than the threshold or has a critical pattern |

A result of `Unknown` does not count as exceeding the threshold. Colours are only used in a terminal, and not when `NO_COLOR` is set.

---

## Output Formats

**Terminal** is shown above. **HTML** is a single file you can open or share:

<p align="center">
  <img src="src/CiOpt_HTML_Report.png" alt="CiOpt Report Preview" width="75%" />
</p>

**JSON** contains everything CiOpt found (shortened here):

```json
{
  "tool": "CiOpt",
  "total_functions": 1,
  "worst_complexity": "O(n^2)",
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
          "anti_patterns": [{"name": "strcat_in_loop", "severity": "critical", "lineno": 7, "description": "...", "suggestion": "..."}],
          "dead_code": [],
          "severity": "critical"
        }
      ]
    }
  ]
}
```

---

## VS Code Extension

Search for **CiOpt-Core** in the Extensions panel, open a C file, right-click and choose **CiOpt-Core: Analyze This File**. See the [extension README](ciopt-core/README.md).

<p align="center">
  <img src="src/Usage_Extension.png" alt="Right-click in the editor to analyze a file" width="85%" />
</p>

---

## Use in CI

```yaml
# .github/workflows/complexity.yml
name: Code Complexity Check
on: [push, pull_request]

jobs:
  complexity-check:
    runs-on: ubuntu-latest
    steps:
      - uses: actions/checkout@v7
      - name: Build CiOpt
        run: |
          git clone --depth 1 https://github.com/asifahamed-ece/ciopt.git "$RUNNER_TEMP/ciopt"
          make -C "$RUNNER_TEMP/ciopt"
      - name: Check complexity
        run: '"$RUNNER_TEMP/ciopt/ciopt" analyze src/ --threshold "O(n^2)"'
```

The step fails when CiOpt exits with 1 or 2.

---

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

---

## How It Works

1. **Parse.** Tree-sitter turns the source into a syntax tree, which is converted to a smaller one (`parser/`).
2. **Count loop passes.** Each loop is constant, logarithmic, linear or unknown, judged by how the variables in its condition change.
3. **Add up costs from the inside out.** Statements in sequence cost as much as the most expensive one. A loop costs its passes times one pass. A call costs what the called function costs, taken from the same file or from a table of C library functions.
4. **Solve recursion** from the number of calls on one path and from how the arguments shrink.
5. **Look for patterns and unreachable code**, then write the report (`reporting/`).

Steps 2 to 4 are in `analyzer/complexity_estimator.c`.

## Limits

- Different sizes (`n`, `m`, a string's length) are all treated as `n`, and a cost with no class of its own is rounded up: `n^2 log n` is shown as `O(n^3)`.
- Functions in other files, function pointers and unknown library calls are assumed to be `O(1)`.
- The preprocessor is not run. Both sides of `#if` are read, and loops hidden in macros are not seen.
- Loops built from `goto` are reported as `Unknown`.
- Loops that wait for hardware or run forever are not counted; `-v` says where this happens.
- Big-O says how cost grows, not how long code takes.
- C++ is not supported.

---

## Running Tests

`make test` runs unit tests, command-line tests, and `tests/corpus/`: small C files that each state the right answer. To add a case, write a file starting with `// EXPECT function_name O(n) | reason`. Wrong answers that are accepted for now are listed in `tests/run_corpus.py`.

---

## Contributing

We welcome contributions! Here's how you can help:

### Setting Up Your Development Environment

```bash
# Clone the repository
git clone https://github.com/asifahamed-ece/ciopt.git
cd ciopt

# Build in debug mode
make debug

# Run tests
make test
```

### Areas We'd Love Help With

- **New anti-pattern detectors** — Found a common C performance pitfall? Add a detector, with a small file in `tests/corpus/detectors/`
- **Better complexity heuristics** — Improve our estimation algorithms
- **More output formats** — Markdown, SARIF, IDE integrations
- **Documentation** — Tutorials, examples, better error messages
- **Bug fixes** — Found a false positive or missed pattern?

### Coding Standards

- Follow the existing code style (K&R with 4-space indentation)
- Write tests for new features
- Update documentation
- Keep functions small and focused

### Creating Pull Requests

1. Fork the repository
2. Create a feature branch (`git checkout -b feature/amazing-feature`)
3. Commit your changes (`git commit -m 'Add amazing feature'`)
4. Push to your branch (`git push origin feature/amazing-feature`)
5. Open a Pull Request

Please also review our [Code of Conduct](CODE_OF_CONDUCT.md).

---

## License

[MIT](LICENSE) © 2026 Asif Ahamed. CiOpt includes Tree-sitter; see [third-party notices](THIRD_PARTY_NOTICES.txt).

---

## Acknowledgments

- **[FiOpt](https://github.com/ahamedfaisal-dot/fiops)** by [Ahamed Faisal](https://github.com/ahamedfaisal-dot) — The original Python complexity analyzer that inspired CiOpt
- **[Tree-sitter](https://tree-sitter.github.io/)** — The incredible parsing library that makes CiOpt possible

---

<p align="center">
  <b>CiOpt</b> — The C companion to FiOpt. Stop shipping slow code.
</p>

<p align="center">
  <img src="https://img.shields.io/badge/C%20Standard-C11-blue?logo=c" alt="C11" />
  <img src="https://img.shields.io/badge/Parser-Tree--sitter-orange?logo=github" alt="Tree-sitter" />
  <img src="https://img.shields.io/badge/Made%20with-%E2%9D%A4-red" alt="Made with love" />
</p>
