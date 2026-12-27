// A helper is judged by the arguments the interrupt gives it.
enum { MODE_TASK, MODE_ISR };
static void put(int x, bool wait) { if (wait) vTaskDelay(1); buffer[x] = 1; }
static void put_early(int x, int wait) { if (!wait) return; vTaskDelay(1); }
static void put_mode(int x, int mode) { if (mode == MODE_TASK) xQueueSend(q, &x, 0); }
static void put_waiting(int x, bool wait)
{
    if (wait) vTaskDelay(1); // RULE isr_unsafe_call: EXTI1_IRQHandler -> put_waiting -> vTaskDelay
}
static void put_changed(int x, bool wait)
{
    wait = x > 3;
    if (wait) vTaskDelay(1); // RULE isr_unsafe_call
}
static void put_cmsis(int x, uint32_t timeout)
{
    osMessageQueuePut(q, &x, 0, timeout); // RULE isr_unsafe_call: EXTI1_IRQHandler -> put_cmsis -> osMessageQueuePut
}
static void put_cmsis_now(int x, uint32_t timeout) { osMessageQueuePut(q, &x, 0, timeout); }
void EXTI0_IRQHandler(void)
{
    put(1, false); put_early(1, 0); put_mode(1, MODE_ISR); put_waiting(1, pdFALSE);
    put_changed(1, false); put_cmsis(1, 0); put_cmsis_now(1, 0);
}
void EXTI1_IRQHandler(void) { put_waiting(1, true); put_cmsis(1, 10); }
void task(void *arg) { for (;;) { put(1, true); put_early(1, 1); put_mode(1, MODE_TASK); } }
