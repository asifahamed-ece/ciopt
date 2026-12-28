# CiOpt-Core

**Find slow and unsafe C code without leaving VS Code.**

CiOpt-Core finds interrupt and FreeRTOS mistakes, slow or unsafe patterns and unreachable code in a C file, and shows the Big-O complexity of every function. It is made for people learning embedded C, for example on an ESP32 or STM32, and works on any C code. It reads your code without compiling or running it, and everything stays on your computer.

![Report listing each function with its complexity and suggestions, most serious first](https://raw.githubusercontent.com/asifahamed-ece/ciopt/main/ciopt-core/images/CiOpt_Warn_Suggestion.png)

## How to use

1. Open a `.c` or `.h` file.
2. Right-click in the editor and choose **CiOpt-Core: Analyze This File**.
3. The report opens beside your code, with the most serious functions first. Open **Why** to see the reasons for a result.
4. Findings are also underlined in the code and listed in the **Problems** panel, with the name of the rule.

Unsaved changes are saved before the file is analyzed.

![Right-click menu with CiOpt-Core: Analyze This File at the top](https://raw.githubusercontent.com/asifahamed-ece/ciopt/main/ciopt-core/images/Usage_Extension.png)

## What it finds

| | |
|---|---|
| **Interrupt and FreeRTOS mistakes** | Calls that are not allowed or too slow in an interrupt handler, waiting inside a critical section, tasks that can return, and loops that wait for a variable without `volatile` |
| **Complexity** | From `O(1)` to `O(n!)` for each function, with a confidence value. `Unknown` when it cannot be worked out |
| **Slow patterns** | `strcat` in loops, `strlen` in loop conditions, `realloc` on every pass |
| **Unsafe calls** | `gets()`, which can write past the end of a buffer |
| **Recursion problems** | No path that ends it, or the same work done repeatedly |
| **Unreachable code** | Statements after `return`, `break`, `continue`, `goto`, `exit()` and endless loops |

## Settings

| Setting | Default | Meaning |
|---|---|---|
| `ciopt-core.analyzeOnSave` | `false` | Analyze `.c` and `.h` files when you save them, and update the underlines without opening the report. If this fails, the reason is in the **CiOpt-Core** output channel |

Underlines go away when you close the file. To silence a finding, write `// ciopt-ignore: rule_name` on its line. A complexity result cannot be silenced by a comment; change `threshold` in `.ciopt.conf` instead.

Put a `.ciopt.conf` file in your workspace folder, or beside the C file if no folder is open, to turn off rules, change the complexity threshold or name your own interrupt handlers. See the [list of settings](https://github.com/asifahamed-ece/ciopt#configuration-file).

## Good to know

- A function is underlined for its complexity when it exceeds the complexity threshold: `O(n^3)` or worse by default. The report shows every function.
- It also works in folders you have not marked as trusted, since your code is only read.
- Results are estimates. Only the open file is analyzed, so mistakes that involve another file are not found, and functions in other files are assumed to be `O(1)`. Also, loops hidden in macros are not seen. See [all limits](https://github.com/asifahamed-ece/ciopt#limits).
- C++ is not supported.
- To check a whole folder, or to use CiOpt in CI, get the [command-line version](https://github.com/asifahamed-ece/ciopt).

## Requirements

- VS Code **1.125.0** or newer
- Linux (x64, ARM64), macOS (Intel, Apple Silicon) or Windows (x64). On other systems, build it from source

## Building from source

You need Node.js, GNU Make and a C11 compiler.

```bash
git clone https://github.com/asifahamed-ece/ciopt.git
cd ciopt/ciopt-core
npm ci
make -C engine      # build the engine first
npm test            # run the tests in VS Code
npx @vscode/vsce package --target linux-x64    # use your own platform
```

To try your changes, open this folder in VS Code and press F5.

## Help and license

Report problems and wrong results in [GitHub issues](https://github.com/asifahamed-ece/ciopt/issues). To contribute, see the [guide](https://github.com/asifahamed-ece/ciopt/blob/main/CONTRIBUTING.md).

Developed by [Asif Ahamed](https://github.com/asifahamed-ece) and inspired by [FiOpt](https://github.com/ahamedfaisal-dot/fiops) by [Ahamed Faisal](https://github.com/ahamedfaisal-dot). Parsing by [Tree-sitter](https://tree-sitter.github.io/). [MIT license](https://github.com/asifahamed-ece/ciopt/blob/main/LICENSE).
