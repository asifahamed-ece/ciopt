// Handlers of another file are registered here.
void app_main(void)
{
    gpio_isr_handler_add(4, on_button, NULL);
    gpio_isr_handler_add(5, (gpio_isr_t)&on_wake, NULL);
    gpio_isr_handler_add(6, table_entry, NULL);
    gpio_isr_handler_add(7, not_ours, NULL);
    xTaskCreate(worker, "w", 2048, NULL, 1, NULL);
}
static void not_ours(void *arg) { count++; }
void (*table_entry)(void *);
