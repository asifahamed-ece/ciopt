// Two files define board_led(), and logger() may be a macro: nobody knows what
// is meant, so nothing is reported.
void EXTI0_IRQHandler(void) { board_led(); logger(); variants(); }
void EXTI1_IRQHandler(void) { xQueueReset(q); }  // RULE isr_unsafe_call: EXTI1_IRQHandler -> xQueueReset
