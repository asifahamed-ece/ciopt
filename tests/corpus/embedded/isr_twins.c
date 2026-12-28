// Two definitions of one name, chosen by #if.
#ifdef USE_QUEUE
static void put(char c) { xQueueSend(q, &c, 0); } // RULE isr_unsafe_call: EXTI0_IRQHandler -> put -> xQueueSend
#else
static void put(char c) { buffer[n++] = c; }
#endif
void EXTI0_IRQHandler(void) { put('x'); }

#ifdef A
static void store(void) { flag = 1; }
void EXTI1_IRQHandler(void) { store(); }
#else
static void store(void) { vTaskDelay(1); }
void EXTI1_IRQHandler(void) { flag = 1; }
void any_task(void) { store(); }
#endif

void EXTI2_IRQHandler(void)
{
#if USE_RTOS
    xSemaphoreGive(ready); // RULE isr_unsafe_call
#else
    flag = 1;
#endif
}
