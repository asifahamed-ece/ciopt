# Contributing to CiOpt

Bug reports, wrong results and new detectors are welcome. Please read the [Code of Conduct](CODE_OF_CONDUCT.md) first.

## Report a wrong result

Open an issue with a small C function, the answer CiOpt gives, and the answer you expect.

## Build and test

You need Git, GNU Make, a C11 compiler (GCC, Clang or MinGW-w64) and Python 3.

```bash
git clone https://github.com/asifahamed-ece/ciopt.git
cd ciopt
make                # build ./ciopt
make test           # run all tests
make debug          # build ./ciopt-debug with address and undefined-behaviour checks
make test-debug     # run all tests with those checks
```

To work on the VS Code extension, see its [README](ciopt-core/README.md#building-from-source).

## How It Works

1. **Parse.** Tree-sitter turns the source into a syntax tree, which is converted to a smaller one (`parser/`).
2. **Count loop passes.** Each loop is constant, logarithmic, linear or unknown, judged by how the variables in its condition change.
3. **Add up costs from the inside out.** Statements in sequence cost as much as the most expensive one. A loop costs its passes times one pass. A call costs what the called function costs, taken from the same file or from a table of C library functions.
4. **Solve recursion** from the number of calls on one path and from how the arguments shrink.
5. **Look for patterns and unreachable code**, then write the report (`reporting/`).

Steps 2 to 4 are in `analyzer/complexity_estimator.c`.

## Source layout

| Path | Contents |
|---|---|
| `src/main.c` | Command line |
| `src/ciopt/parser/` | Reading files and building the syntax tree |
| `src/ciopt/analyzer/` | Complexity, patterns and unreachable code |
| `src/ciopt/reporting/` | Terminal, HTML and JSON reports |
| `tests/` | Unit tests, command-line tests and the answer corpus |
| `ciopt-core/` | VS Code extension |
| `vendor/` | Tree-sitter and its C grammar |

## Add a test case

`tests/corpus/` holds small C files that each state the right answer. Start a file with one line per function:

```c
// EXPECT function_name O(n) | reason
```

Cases for patterns and unreachable code go in `tests/corpus/detectors/`; copy the first lines of a file there. For a new detector, also add code that must **not** be reported. Wrong answers that are accepted for now are listed in `tests/run_corpus.py`.

## Send a change

1. Fork the repository and create a branch.
2. Follow the existing style: K&R with 4-space indentation, and small functions.
3. Add a test, and update the documentation if behaviour changes.
4. Run `make test-debug`.
5. Open a pull request.
