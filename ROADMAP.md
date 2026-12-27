# Roadmap

Ideas for upcoming versions of CiOpt, most useful first. Nothing here is implemented yet unless it says so.

## Direction

Big-O is rarely what breaks C code. The goal is to make CiOpt a **zero-setup checker that catches interrupt and RTOS mistakes in STM32, ESP32 and FreeRTOS code before the board is flashed**. Complexity analysis stays, and supports these checks.

## Next: interrupt and RTOS checks

Version 0.3 adds `isr_unsafe_call`, `isr_mutex`, `isr_slow_call`, `blocking_in_critical` and `task_returns`, which look at one file at a time. Still open:

### 1. Follow calls across files

A handler often reaches a forbidden call through a function in another file. These rules, and the complexity results, need to follow it there.

### 2. More about missing `volatile`

`missing_volatile` reports loops that wait for a number an interrupt in the same file writes. Still open: handlers in another file, structs and arrays, project typedefs, and variables that the interrupt reads and other code writes.

### 3. Hardware waits without a timeout

Loops such as `while (!(USART1->SR & USART_SR_TXE));` that can hang forever. A rule named `endless_wait` was tried and left out: outside interrupts these waits are nearly always intended, and inside interrupts there were too few to judge. See [the design notes](docs/design/0.6-shared-data-and-waits.md).

### 4. Loops inside interrupts

List each loop in a handler and whether its number of passes is fixed or grows with the input.

## Analysis gaps

- Follow calls across files; today a function in another file counts as `O(1)`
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
