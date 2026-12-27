static void hidden_elsewhere(void) { vTaskDelay(1); }
void second(void)
{
    vTaskDelay(1);              // RULE isr_unsafe_call: HAL_UART_RxCpltCallback (it.c) -> first (log.c) -> second (deep.c) -> vTaskDelay
}
// Calls that lead back do not go on forever
void quiet_print(int id) { log_event(id); }
