// Macros that ask whether an interrupt is running.
#define ACTIVE() (__get_IPSR() != 0U)
#define ACTIVE_BITS() ((SCB->ICSR & 0x1FF) != 0)
#define ACTIVE_CALL xPortInIsrContext()
#define ACTIVE_TWICE(x) (ACTIVE() && (x))
#define CHECK_TASK() if (xPortInIsrContext()) return
#define CHECK_AGAIN() CHECK_TASK()
#define CHECK_WHOLE() do { if (xPortInIsrContext()) { return; } } while (0)
#define CHECK_WHOLE() do { if (xPortInIsrContext()) return; } while (0)
#define CHECK_VALUE(x) if (!(x)) return
#define READY(x) ((x) > 3)
static void by_condition(void)
{
    if (!ACTIVE()) vTaskDelay(1);
    if (!ACTIVE_BITS()) vTaskDelay(1);
    if (!ACTIVE_CALL) vTaskDelay(1);
    if (!ACTIVE_TWICE(1)) vTaskDelay(1);
    bool active = ACTIVE();
    if (!active) vTaskDelay(1);
    if (READY(count)) vTaskDelay(1); // RULE isr_unsafe_call
}
static void by_return(void) { CHECK_TASK(); vTaskDelay(1); }
static void by_return_again(void) { CHECK_AGAIN(); vTaskDelay(1); }
static void by_whole_return(void) { CHECK_WHOLE(); vTaskDelay(1); }
static void by_whole_return(void) { CHECK_WHOLE(); vTaskDelay(1); }
static void by_value(void)
{
    vTaskDelay(1); // RULE isr_unsafe_call
    CHECK_VALUE(count);
    osDelay(1); // RULE isr_unsafe_call
}
void EXTI0_IRQHandler(void) { by_condition(); by_return(); by_return_again(); by_whole_return(); by_value(); }

#ifdef ONE
#define EITHER() xPortInIsrContext()
#else
#define EITHER() (0)
#endif
void EXTI1_IRQHandler(void) { if (!EITHER()) vTaskDelay(1); }

// if (...) in a macro guards what follows it
#define IF_TASK if (!xPortIsInsideInterrupt())
#define WHEN_TASK() if (!xPortIsInsideInterrupt())
#define ONLY_TASK() IF_TASK
#define NOTE(x) do { if (xPortInIsrContext()) note_isr(x); else note(x); } while (0)
static void by_open_if(void) { IF_TASK { vTaskDelay(1); } }
static void by_open_call(void) { WHEN_TASK() { vTaskDelay(1); } }
static void by_open_name(void) { ONLY_TASK() { vTaskDelay(1); } }
static void by_whole_if(void) { NOTE(1); vTaskDelay(1); } // RULE isr_unsafe_call
void EXTI2_IRQHandler(void) { by_open_if(); by_open_call(); by_open_name(); by_whole_if(); }
