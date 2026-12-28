// A number counts as a wait only if this file shows its value.
#define TWO 2
#define TICKS (HALF_SECOND * 2)
#define COMPUTED (5 + 5)
enum { FIRST, SECOND, THIRD, OUTSIDE = ELSEWHERE };
void EXTI0_IRQHandler(void)
{
    osMessageQueuePut(q, &x, 0, 2); // RULE isr_unsafe_call
    osMessageQueuePut(q, &x, 0, TWO); // RULE isr_unsafe_call
    osMessageQueuePut(q, &x, 0, THIRD); // RULE isr_unsafe_call
    osMessageQueuePut(q, &x, 0, FIRST);
    osMessageQueuePut(q, &x, 0, OUTSIDE);
    osMessageQueuePut(q, &x, 0, TICKS);
    osMessageQueuePut(q, &x, 0, COMPUTED);
}
void section(void)
{
    taskENTER_CRITICAL();
    xQueueReceive(q, &r, 2); // RULE blocking_in_critical
    xQueueReceive(q, &r, TWO); // RULE blocking_in_critical
    xQueueReceive(q, &r, TICKS);
    xQueueReceive(q, &r, OUTSIDE);
    taskEXIT_CRITICAL();
}
