// Endings hidden in macros and in declarations.
#include <stdnoreturn.h>
#define STOP() do { count++; vTaskDelete(NULL); } while (0)
#define FAIL_NOW() assert(0)
#define END_TASK vTaskDelete(NULL)
#define spin() while (1)
#define spin_for() for (;;)
#define again() goto start
#define finish() return
#define LOG(...) printf(__VA_ARGS__)
#define add(x) ((x) + 1)
#define START(f) xTaskCreate(f, "t", 128, NULL, 1, NULL)
#define create xTaskCreate
_Noreturn void halt(void);
__attribute__((noreturn)) void halt_too(void);
static noreturn void stop_here(void) { count++; }
static void by_macro(void *arg) { if (x) { STOP(); y++; return; } for (;;) x++; }
static void by_assert(void *arg) { if (x) { FAIL_NOW(); y++; return; } for (;;) x++; }
static void by_name(void *arg) { x++; END_TASK; }
static void by_loop(void *arg) { x++; spin(); }
static void by_for(void *arg) { x++; spin_for(); }
static void by_goto(void *arg) { start: x++; again(); }
static void by_return(void *arg) { vTaskDelay(1); finish(); }
static void by_prototype(void *arg) { if (x) { halt(); y++; return; } for (;;) x++; }
static void by_attribute(void *arg) { if (x) { halt_too(); y++; return; } for (;;) x++; }
static void by_definition(void *arg) { if (x) { stop_here(); y++; return; } for (;;) x++; }
static void logs(void *arg) { LOG("done"); } // RULE task_returns
static void adds(void *arg) { x = add(x); } // RULE task_returns
void start(void)
{
    create(by_macro, "t", 128, NULL, 1, NULL);
    create(by_assert, "t", 128, NULL, 1, NULL);
    create(by_name, "t", 128, NULL, 1, NULL);
    create(by_loop, "t", 128, NULL, 1, NULL);
    create(by_for, "t", 128, NULL, 1, NULL);
    create(by_goto, "t", 128, NULL, 1, NULL);
    create(by_return, "t", 128, NULL, 1, NULL);
    create(by_prototype, "t", 128, NULL, 1, NULL);
    create(by_attribute, "t", 128, NULL, 1, NULL);
    create(by_definition, "t", 128, NULL, 1, NULL);
    create(logs, "t", 128, NULL, 1, NULL);
    create(adds, "t", 128, NULL, 1, NULL);
    START(adds);
}
