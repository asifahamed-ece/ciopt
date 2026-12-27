# Roadmap

Ideas for upcoming versions of CiOpt, most useful first. Nothing here is implemented yet unless it says so.

## Direction

Big-O is rarely what breaks C code. The goal is to make CiOpt a **zero-setup checker that catches interrupt and RTOS mistakes in STM32, ESP32 and FreeRTOS code before the board is flashed**. Complexity analysis stays, and supports these checks.

## Before the next release

The interrupt checks, baselines, SARIF, editor underlines, the GitHub Action and the pre-commit hook are written but not released. Planned as version 0.4.0:

1. Get the build and the tests to pass on Windows and macOS. So far this work was only tested on Linux.
2. Try the new rules on 20 to 30 public firmware projects and read the findings (see [Before adding a rule](#before-adding-a-rule)). `missing_volatile` has only found planted mistakes so far.
3. Set the version to 0.4.0 in the engine and raise the version of the extension.
4. Push the tag `v0.4.0` and publish the draft release. The README examples for the Action and pre-commit use that tag and do not work before.
5. Try the Action from another repository, then publish the extension to the Marketplace.

## Next: interrupt and RTOS checks

The `isr_` rules follow calls between files (see [the design notes](docs/design/0.5-calls-across-files.md)). `blocking_in_critical`, `task_returns` and `missing_volatile` look at one file at a time. Still open:

### 1. The other rules across files

- `task_returns`: tasks are often created in another file
- `missing_volatile`: a flag that a handler in another file sets
- `isr_mutex`: a mutex that another file creates
- Complexity: a function in another file counts as `O(1)`
- VS Code analyzes only the open file, so it does not see calls into other files

### 2. Interrupt priorities

On Cortex-M, a handler that calls a `FromISR` function must not have a more urgent priority than `configMAX_SYSCALL_INTERRUPT_PRIORITY`. Compare the priorities given to `HAL_NVIC_SetPriority` or `NVIC_SetPriority` with `FreeRTOSConfig.h`. The setting is in another file, so this uses the links between files.

### 3. More about missing `volatile`

`missing_volatile` reports loops that wait for a number an interrupt in the same file writes. Still open: handlers in another file, structs and arrays, project typedefs, and variables that the interrupt reads and other code writes.

### 4. Hardware waits without a timeout

Loops such as `while (!(USART1->SR & USART_SR_TXE));` that can hang forever. A rule named `endless_wait` was tried and left out: outside interrupts these waits are nearly always intended, and inside interrupts there were too few to judge. See [the design notes](docs/design/0.6-shared-data-and-waits.md).

### 5. Loops inside interrupts

List each loop in a handler and whether its number of passes is fixed or grows with the input.

## Analysis gaps

- Loops hidden in macros, such as `list_for_each`
- Loops built from `goto`, now reported as `Unknown`
- Detectors that were once described but never written: unsafe `strcpy`/`sprintf`, missing `NULL` check after `malloc`, `malloc` in loops, unused variables
- `data_structure_analyzer.c` is an empty placeholder: implement it or remove it

Known wrong answers are listed in `tests/run_corpus.py`.

## Maintenance

- Remove the parts of `vendor/` that the build does not use. They cause about 40 security alerts and take up 6 MB. Write down the tree-sitter versions first
- Publish the extension to the Marketplace from GitHub Actions
- Sign the macOS program so it runs without a warning

## Before adding a rule

Embedded developers quickly stop using a tool that raises false alarms. For each new rule:

1. Add small test files to `tests/corpus/`, including code that must **not** be reported.
2. Run it on 20 to 30 public firmware projects and check the findings by hand.
3. Turn it on by default only if at least 80% of the findings are real.
