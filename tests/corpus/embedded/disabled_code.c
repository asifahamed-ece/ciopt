// #if with a constant that this file defines as 0 is the same as #if 0.
#define USE_A 0
#define USE_B 1
#ifdef BOARD
#define USE_C 0
#else
#define USE_C 1
#endif
void EXTI0_IRQHandler(void)
{
#if USE_A
    xQueueSend(q, &x, 0);
#else
    vTaskDelay(1); // RULE isr_unsafe_call
#endif
#if USE_B
    xQueueSend(q, &x, 0); // RULE isr_unsafe_call
#elif USE_A
    vTaskDelay(1);
#endif
#if USE_C
    xQueueSend(q, &x, 0); // RULE isr_unsafe_call
#endif
#if USE_D
    xQueueSend(q, &x, 0); // RULE isr_unsafe_call
#endif
}
void section(void)
{
    taskENTER_CRITICAL();
#if USE_A
    vTaskDelay(1);
#endif
    taskEXIT_CRITICAL();
}
#define USE_D 0
