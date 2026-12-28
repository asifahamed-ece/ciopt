void logger(void) { vTaskDelay(1); }
// The checks know this name; it is judged where it is called
void xQueueReset(void *q) { vTaskDelay(1); }
// Both halves of an #if are one file
#ifdef FAST
void variants(void) { vTaskDelay(1); }  // RULE isr_unsafe_call: EXTI0_IRQHandler (it.c) -> variants (logger.c) -> vTaskDelay
#else
void variants(void) { vTaskDelay(2); }  // RULE isr_unsafe_call: EXTI0_IRQHandler (it.c) -> variants (logger.c) -> vTaskDelay
#endif
