static void put(int c) { printf("%d", c); }     // RULE isr_slow_call: EXTI0_IRQHandler (it.c) -> log_event (log.c) -> put -> printf
void log_event(int id)
{
    put(id);
    quiet_print(id);
    printf("%d", id);           // RULE isr_slow_call: EXTI0_IRQHandler (it.c) -> log_event (log.c) -> printf
    puts("x");                  // ciopt-ignore: isr_slow_call
}
// What the caller passed is not known
void by_parameter(int wait) { if (wait) vTaskDelay(wait); }
void shadowed(int x) { vTaskDelay(1); }
void task_work(void) { vTaskDelay(1); }
// Not visible to other files
static void hidden(void) { vTaskDelay(1); }
void TIM2_IRQHandler(void) { own_file_first(); }
void own_file_first(void) { vTaskDelay(1); }    // RULE isr_unsafe_call: TIM2_IRQHandler -> own_file_first -> vTaskDelay
void first(void) { second(); hidden_elsewhere(); }
