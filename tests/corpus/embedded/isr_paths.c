// Calls reached through functions of the same file.
static void deep(char c)
{
    xQueueSend(log_queue, &c, 0); // RULE isr_unsafe_call: HAL_UART_RxCpltCallback -> deep -> xQueueSend
}
static void log_byte(char c) { deep(c); }
static void ping(int n);
static void pong(int n)
{
    if (n) ping(n - 1);
    vTaskDelay(1); // RULE isr_unsafe_call: EXTI0_IRQHandler -> ping -> pong -> vTaskDelay
}
static void ping(int n) { pong(n); }

void EXTI0_IRQHandler(void) { log_byte('a'); ping(3); EXTI0_IRQHandler(); }
void HAL_UART_RxCpltCallback(UART_HandleTypeDef *h) { deep('b'); }

// Only called from a task
static void task_helper(void) { osDelay(10); }
void app(void) { task_helper(); log_byte('c'); }
