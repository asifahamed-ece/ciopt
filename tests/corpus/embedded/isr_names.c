// The name of a call is not always the function we think of.
static void vTaskDelay(int ticks) { count += ticks; }
static int printf(const char *text) { return puts(text); } // RULE isr_slow_call: EXTI0_IRQHandler -> printf -> puts
void EXTI0_IRQHandler(void)
{
    void (*osDelay)(int) = get_function();
    osDelay(1);
    vTaskDelay(1);
    printf("x");
    ops->xQueueSend(q, 0, 0);
    HAL_Delay;
}
static void work(void) { xQueueSend(q, 0, 0); }
void EXTI1_IRQHandler(void) { void (*work)(void) = get_function(); work(); }
void run(void (*xQueueReceive)(void)) { xQueueReceive(); }
void EXTI2_IRQHandler(void) { run(other); }
void EXTI3_IRQHandler(void) { return; osDelay(1); }
void EXTI4_IRQHandler(void) { if (0) osDelay(1); while (0) osDelay(1); }
