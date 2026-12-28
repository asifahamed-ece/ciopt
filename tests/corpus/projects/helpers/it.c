// Handlers that reach a mistake in another file.
void EXTI0_IRQHandler(void)
{
    log_event(1);
    in_header();
    by_parameter(0);
    shadowed(1);
    xQueueSend(q, &x, 0);       // RULE isr_unsafe_call: EXTI0_IRQHandler -> xQueueSend
}
void HAL_UART_RxCpltCallback(void *uart) { first(); }
void only_from_task(void) { task_work(); }

// A function of this file comes before one of another file
static void shadowed(int x) { value = x; }
