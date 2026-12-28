// Which functions count as writing in an interrupt.
static int by_isr, by_attribute, by_registered, by_callback, by_helper, by_shared_helper, by_task, by_passed, by_guarded;

ISR(TIMER1_COMPA_vect) { by_isr = 1; }
void __attribute__((interrupt)) on_pin(void) { by_attribute = 1; }
static void on_button(void *arg) { by_registered = 1; }
void HAL_GPIO_EXTI_Callback(uint16_t pin) { by_callback = pin; }
static void deeper(void) { by_helper = 1; }
static void helper(void) { deeper(); }
static void shared_helper(void) { by_shared_helper = 1; }
static void passed(void) { by_passed = 1; }
static void guarded(void) { by_guarded = 1; }
static void with_guard(void) { if (!xPortInIsrContext()) guarded(); }
static void not_a_handler(void) { by_task = 1; }

void EXTI1_IRQHandler(void)
{
    helper();
    shared_helper();
    passed();
    with_guard();
}

void setup(void)
{
    gpio_isr_handler_add(GPIO_NUM_0, on_button, NULL);
    register_somewhere(passed);
    shared_helper();
    not_a_handler();
}

void waits(void)
{
    while (!by_isr);            // RULE missing_volatile
    while (!by_attribute);      // RULE missing_volatile
    while (!by_registered);     // RULE missing_volatile
    while (!by_callback);       // RULE missing_volatile
    while (!by_helper);         // RULE missing_volatile
    // These are also written outside interrupts, or may be
    while (!by_shared_helper);
    while (!by_passed);
    while (!by_task);
    while (!by_guarded);
}

// A wait inside an interrupt is another problem
static void wait_in_interrupt(void) { while (!by_isr); }
void EXTI2_IRQHandler(void)
{
    while (!by_isr);
    wait_in_interrupt();
}
