static inline void in_header(void) { osDelay(1); }  // RULE isr_unsafe_call: EXTI0_IRQHandler (it.c) -> in_header (util.h) -> osDelay
void second(void);
void quiet_print(int id);
