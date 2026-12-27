// A macro defined in several ways is followed only if all of them agree.
#if configUSE_ISR_API
#define NOTE(q) xQueueSendFromISR(q, &x, NULL)
#define PAUSE
#define WAIT 0
#define TEXT(s) puts_early(s)
#define SWAP(a, b) osDelay(a)
#define MIXED osDelay(1)
#else
#define NOTE(q) xQueueSend(q, &x, 0)
#define PAUSE vTaskDelay(1)
#define WAIT portMAX_DELAY
#define TEXT(s) printf(s)
#define SWAP(b, a) osDelay(a)
#define MIXED() osDelay(1)
#endif
#ifdef ONE
#define SAME(q) xQueueSend(q, &x, 0)
#else
#define SAME(q) xQueueSend(q, &x, 0)
#endif
#define LATER(q) xQueueSendFromISR(q, &x, NULL)
void EXTI0_IRQHandler(void)
{
    NOTE(q); PAUSE; TEXT("a"); SWAP(1, 2); MIXED(); LATER(q);
    osSemaphoreAcquire(s, WAIT);
    SAME(q); // RULE isr_unsafe_call: EXTI0_IRQHandler -> SAME
}
#undef LATER
#define LATER(q) xQueueSend(q, &x, 0)

// Definitions that are never compiled do not exist
#if 0
#define OFF(q) xQueueSendFromISR(q, &x, NULL)
#if NESTED
#define GONE() vTaskDelay(1)
#else
#define GONE() vTaskDelay(1)
#endif
#define GONE_TOO() vTaskDelay(1)
#else
#define OFF(q) xQueueSend(q, &x, 0)
#endif
#if  0 // old
#define ON(q) xQueueSendFromISR(q, &x, NULL)
#elif NEW
#define ON(q) xQueueSend(q, &x, 0)
#endif
void EXTI1_IRQHandler(void)
{
    GONE(); GONE_TOO();
    OFF(q); // RULE isr_unsafe_call: EXTI1_IRQHandler -> OFF
    ON(q); // RULE isr_unsafe_call: EXTI1_IRQHandler -> ON
}

// A parameter is not the function of the same name
#define RUN(delay) delay(5)
#define CALL(free, x) free(x)
#define WITH(printf, ...) printf(__VA_ARGS__)
#define NAMED(malloc) malloc
#define NEAR(delay_ms) delay(delay_ms)
void EXTI2_IRQHandler(void)
{
    RUN(toggle); CALL(release, 3); WITH(rtt, "x"); NAMED(pool)(3);
    NEAR(5); // RULE isr_slow_call: EXTI2_IRQHandler -> NEAR
}

// Timeouts behind a name
#define TICKS pdMS_TO_TICKS(100)
#define NO_TICKS pdMS_TO_TICKS(0)
#define FOREVER portMAX_DELAY
#define FROM_CONFIG pdMS_TO_TICKS(CONFIG_WAIT)
#define TAKE(q, TICKS) xQueueReceive(q, &x, TICKS)
void waits(void)
{
    taskENTER_CRITICAL();
    xQueueReceive(q, &x, TICKS); // RULE blocking_in_critical
    xQueueReceive(q, &x, FOREVER); // RULE blocking_in_critical
    xQueueReceive(q, &x, NO_TICKS); xQueueReceive(q, &x, FROM_CONFIG); TAKE(q, 0);
    taskEXIT_CRITICAL();
}
void EXTI3_IRQHandler(void)
{
    osSemaphoreAcquire(s, TICKS); // RULE isr_unsafe_call
    osSemaphoreAcquire(s, NO_TICKS);
}
