// The question whether an interrupt is running is asked in another file.
void EXTI0_IRQHandler(void) { send(1); }
void send(int x)
{
    if (!called_by_hardware()) { vTaskDelay(1); }
    if (x > 0 && !called_by_hardware()) wait_in_task();
    if (depth()) vTaskDelay(2);         // RULE isr_unsafe_call: EXTI0_IRQHandler -> send -> vTaskDelay
    vTaskDelay(3);                      // RULE isr_unsafe_call: EXTI0_IRQHandler -> send -> vTaskDelay
    if (called_by_hardware()) return;
    vTaskDelay(4);
    wait_in_task();
}
