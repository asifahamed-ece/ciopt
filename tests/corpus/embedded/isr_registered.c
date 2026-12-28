// Handlers that are passed to a registration function.
static void IRAM_ATTR on_button(void *arg) { xQueueSend(q, arg, 0); } // RULE isr_unsafe_call: on_button -> xQueueSend
static void on_uart(void *arg) { vTaskDelay(1); } // RULE isr_unsafe_call
static void on_gpio(void *arg) { osDelay(1); } // RULE isr_unsafe_call
static void on_timer(void *arg) { xSemaphoreGive(s); } // RULE isr_unsafe_call
static void on_pin(void) { delay(10); } // RULE isr_slow_call
static void on_pio(void) { sleep_ms(1); } // RULE isr_slow_call
static void on_dma(void) { sleep_us(1); } // RULE isr_slow_call

// Not handlers
static void IRAM_ATTR fast_code(void) { xQueueSend(q, 0, 0); }
static void on_soft_timer(void *arg) { xQueueSend(q, arg, 0); }
static void argument_only(void *arg) { xQueueSend(q, arg, 0); }
static void handler(void *arg) { xQueueSend(q, arg, 0); }

void setup(void)
{
    gpio_isr_handler_add(GPIO_NUM_0, on_button, argument_only);
    esp_intr_alloc(ETS_UART0_INTR_SOURCE, 0, on_uart, NULL, NULL);
    esp_intr_alloc_intrstatus(1, 0, 0, 0, (intr_handler_t)on_timer, NULL, NULL);
    gpio_isr_register(&on_gpio, NULL, 0, NULL);
    attachInterrupt(digitalPinToInterrupt(2), on_pin, FALLING);
    irq_set_exclusive_handler(PIO0_IRQ_0, on_pio);
    irq_add_shared_handler(DMA_IRQ_0, &on_dma, 0);
    esp_timer_create(&(esp_timer_create_args_t){ .callback = on_soft_timer }, &t);
}
void add(int pin, gpio_isr_t handler) { gpio_isr_handler_add(pin, handler, NULL); }
void add_external(void) { gpio_isr_handler_add(1, elsewhere, NULL); }
