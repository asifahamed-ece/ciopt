// Code that asks whether it runs in an interrupt.
static void send_guarded(int x)
{
    if (xPortInIsrContext()) xQueueSendFromISR(q, &x, NULL);
    else xQueueSend(q, &x, 0);
}
static void send_return(int x)
{
    if (__get_IPSR() != 0U) {
        xQueueSendFromISR(q, &x, NULL);
        return;
    }
    xQueueSend(q, &x, 0);
}
static void send_nested(int x)
{
    for (int i = 0; i < x; i++) {
        if (!xPortIsInsideInterrupt()) { vTaskDelay(1); continue; }
        x--;
    }
    xQueueSend(q, &x, 0); // RULE isr_unsafe_call
}
static void send_variable(int x)
{
    const BaseType_t mode = xPortInIsrContext();
    if (mode == pdTRUE) return;
    xQueueSend(q, &x, 0);
}
static bool running_in_handler(void) { return (SCB->ICSR & SCB_ICSR_VECTACTIVE_Msk) != 0; }
static void send_helper(int x) { if (!running_in_handler()) xQueueSend(q, &x, 0); }
static void give(void) { if (xPortCanYield()) xSemaphoreGive(s); else xSemaphoreGiveFromISR(s, &w); }
static void send_ternary(int x) { k_is_in_isr() ? xQueueSendFromISR(q, &x, 0) : xQueueSend(q, &x, 0); }
static void send_and(int x) { if (x && !xPortInIsrContext() && xQueueSend(q, &x, 0)) x++; }
static void called_guarded(void) { vTaskDelay(1); }
static void send_parameter(int x, bool from_isr)
{
    if (from_isr) xQueueSendFromISR(q, &x, NULL);
    else xQueueSend(q, &x, 0);
}
// Every word that is taken for such a question
static void words(void)
{
    if (!in_isr) vTaskDelay(1);
    if (!inIRQ()) vTaskDelay(1);
    if (!is_isr) vTaskDelay(1);
    if (!isIRQ()) vTaskDelay(1);
    if (!insideInterrupt()) vTaskDelay(1);
    if (!in_interrupt()) vTaskDelay(1);
    if (!cpu_handler_mode()) vTaskDelay(1);
    if (!isr_context) vTaskDelay(1);
    if (!irq_context()) vTaskDelay(1);
    if (!interrupt_context()) vTaskDelay(1);
    if (!xPortInException()) vTaskDelay(1);
    if (!__get_IPSR()) vTaskDelay(1);
    if (!from_isr) vTaskDelay(1);
    if (!fromIRQ) vTaskDelay(1);
    if (!from_interrupt) vTaskDelay(1);
    if (!isr) vTaskDelay(1);
    if (xPortCanYield()) vTaskDelay(1);
    if (uxInterruptNesting == 0) vTaskDelay(1);
}
void EXTI1_IRQHandler(void)
{
    words(); give();
    send_guarded(1); send_return(1); send_nested(1); send_variable(1);
    send_helper(1); send_ternary(1); send_and(1); send_parameter(1, true);
    if (!xPortInIsrContext()) called_guarded();
}

// A result of a FromISR call is not a question about the context
void EXTI2_IRQHandler(void)
{
    if (xQueueSendFromISR(q, &x, NULL) != pdPASS) printf("full"); // RULE isr_slow_call
    if (main_isr_count) vTaskDelay(1); // RULE isr_unsafe_call
    if (irq_count > 3) vTaskDelay(1); // RULE isr_unsafe_call
    if (pin_isr) vTaskDelay(1); // RULE isr_unsafe_call
}

static void irq_active_guard(void)
{
    if (!irq_active()) vTaskDelay(1);
}
void EXTI9_IRQHandler(void) { irq_active_guard(); }
