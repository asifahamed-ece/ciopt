// Logging macros, through one another and with pasted arguments.
#define LOG(...) printf(__VA_ARGS__)
#define LOGF(format, ...) printf("[isr] " format "\n", ##__VA_ARGS__)
#define TRACE(...) LOG(__VA_ARGS__)
void EXTI0_IRQHandler(void)
{
    LOG("a"); // RULE isr_slow_call: EXTI0_IRQHandler -> LOG // SUGGESTS Print outside
    LOGF("a %d", 1); // RULE isr_slow_call
    TRACE("a"); // RULE isr_slow_call: EXTI0_IRQHandler -> TRACE
}
// A macro parameter may have the name of a mutex
#define GIVE(lock) xSemaphoreGiveFromISR(lock, NULL)
#define NEW_LOCK(x) xSemaphoreCreateMutex()
void init(void) { lock = xSemaphoreCreateMutex(); other = NEW_LOCK(1); }
void EXTI1_IRQHandler(void)
{
    GIVE(ready);
    xSemaphoreGiveFromISR(other, NULL);
    xSemaphoreGiveFromISR(lock, NULL); // RULE isr_mutex
}
