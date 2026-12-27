void on_button(void *arg)
{
    xQueueSend(q, &arg, 0);     // RULE isr_unsafe_call: on_button (button.c) -> xQueueSend
    wake();
}
void on_wake(void *arg) { printf("x"); }    // RULE isr_slow_call: on_wake (button.c) -> printf
static void wake(void) { osDelay(1); }      // RULE isr_unsafe_call: on_button (button.c) -> wake -> osDelay
void table_entry(void *arg) { vTaskDelay(1); }
void not_ours(void *arg) { vTaskDelay(1); }
void worker(void *arg) { for (;;) vTaskDelay(1); }
