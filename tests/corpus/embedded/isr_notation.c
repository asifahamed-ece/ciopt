// The ways compilers mark an interrupt handler.
ISR(TIMER1_OVF_vect) { xQueueSend(q, 0, 0); } // RULE isr_unsafe_call: TIMER1_OVF_vect -> xQueueSend
ISR(ADC_vect, ISR_NOBLOCK) { printf("x"); } // RULE isr_slow_call: ADC_vect -> printf
void __attribute__((interrupt)) uart_isr(void) { vTaskDelay(1); } // RULE isr_unsafe_call: uart_isr -> vTaskDelay
__attribute__((interrupt("IRQ"))) void dma_isr(void) { vTaskDelay(1); } // RULE isr_unsafe_call
__irq void adc_isr(void) { vTaskDelay(1); } // RULE isr_unsafe_call
static void helper(void) { osDelay(1); } // RULE isr_unsafe_call: pin_isr -> helper -> osDelay
void __attribute__((interrupt)) pin_isr(void) { helper(); }

// Where the code is stored says nothing
void IRAM_ATTR fast_path(void) { vTaskDelay(1); printf("x"); }
__attribute__((section(".iram"), noinline)) void other_path(void) { vTaskDelay(1); }
