# Roadmap

Ideas for upcoming versions of CiOpt, most useful first. Nothing here is implemented yet unless it says so.

## Direction

Big-O is rarely what breaks C code. The goal is to make CiOpt a **zero-setup checker that catches interrupt and RTOS mistakes in STM32, ESP32 and FreeRTOS code before the board is flashed**. Complexity analysis stays, and supports these checks.

## Next: interrupt and RTOS checks

### 1. Unsafe calls inside interrupts

Report calls that block, allocate or are not allowed in an interrupt handler, even when a helper function hides them:

```
HAL_UART_RxCpltCallback -> log_byte -> HAL_Delay
```

- Find handlers by name: `*_IRQHandler`, `HAL_*Callback`, ESP-IDF handlers registered with `gpio_isr_handler_add` or `esp_intr_alloc`
- Flag `HAL_Delay`, `printf`, `malloc`, `free`, and FreeRTOS calls that need their `FromISR` version
- Show the full call path

CiOpt already follows calls within one file. Following them across files is needed for real projects.

### 2. Missing `volatile`

Report variables that an interrupt handler writes and other code reads, or the other way round, when they are not `volatile` or atomic.

### 3. Hardware waits without a timeout

Report loops such as `while (!(USART1->SR & USART_SR_TXE));` that can hang forever. CiOpt already recognizes waiting loops, so this mostly needs a rule for "has no way out". Report it as information, not as an error: some of these waits are intended.

### 4. Loops inside interrupts

List each loop in a handler and whether its number of passes is fixed or grows with the input.

## Making results easy to use

- **SARIF output**, so findings appear in GitHub code scanning
- **Silencing one finding** with a comment, for example `// ciopt-ignore: isr-blocking-call`
- **Baseline file**, so an existing project only sees new findings
- **Problems in the VS Code editor**: underline the line itself, not only a separate report
- **Configuration file** for thresholds, excluded folders and extra handler names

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
