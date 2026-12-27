// What a helper does may depend on the arguments the interrupt gives it, which
// are not followed. Calls that a parameter decides about are never reported.
static void direct(bool wait) { if (wait) vTaskDelay(1); else osDelay(1); }
static void early(int wait) { if (!wait) return; vTaskDelay(1); }
static void early_nested(int wait) { if (wait) { if (busy) return; } vTaskDelay(1); }
static void stop_early(int wait) { while (1) { if (wait) break; vTaskDelay(1); } }
static void local(int mode) { bool wait = mode == 1; if (wait) vTaskDelay(1); }
static void assigned(int mode) { bool wait; wait = mode; bool again = wait; if (again) vTaskDelay(1); }
static void chosen(int mode) { bool wait = false; if (mode) wait = true; if (wait) vTaskDelay(1); }
static void switched(int mode) { int wait; switch (mode) { case 1: wait = 1; } if (wait) vTaskDelay(1); }
static void looped(int n) { int seen = 0; while (n--) seen++; if (seen) vTaskDelay(1); }
static void member(struct options *o) { struct options mine; mine.wait = o->wait; if (mine.wait) vTaskDelay(1); }
static void filled(int device) { int wait; read_flag(device, &wait); if (wait) vTaskDelay(1); }
static void by_switch(int mode) { switch (mode) { case 1: vTaskDelay(1); break; } }
static void by_value(int mode) { mode ? vTaskDelay(1) : (void)0; mode && xQueueSend(q, 0, 0); }
static void by_loop(int n) { for (int i = 0; i < n; i++) vTaskDelay(1); }
static void timeout(uint32_t wait) { osMessageQueuePut(q, &m, 0, wait); }
static void inner(void) { vTaskDelay(1); }
static void outer(bool wait) { if (wait) inner(); }

static void always(int n)
{
    vTaskDelay(1); // RULE isr_unsafe_call: EXTI0_IRQHandler -> always -> vTaskDelay
    if (n) count++;
    osDelay(1); // RULE isr_unsafe_call
}
static void global(int n)
{
    int own = count;
    if (own > 3) vTaskDelay(1); // RULE isr_unsafe_call
}
void EXTI0_IRQHandler(void)
{
    direct(true); early(1); early_nested(1); stop_early(0); local(1); assigned(1); chosen(1);
    switched(1); looped(1); member(&o); filled(1); by_switch(1); by_value(1); by_loop(1);
    timeout(10); outer(true); always(1); global(1);
}
// The parameter of a handler comes from the hardware
void HAL_GPIO_EXTI_Callback(uint16_t pin)
{
    if (pin == 1) vTaskDelay(1); // RULE isr_unsafe_call
}
