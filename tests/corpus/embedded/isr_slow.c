// Slow calls, and the ones that are fine.
void DMA1_IRQHandler(void)
{
    HAL_Delay(1); // RULE isr_slow_call: DMA1_IRQHandler -> HAL_Delay
    puts("a"); // RULE isr_slow_call
    char *p = malloc(4); // RULE isr_slow_call
    free(p); // RULE isr_slow_call
    ESP_LOGI(TAG, "x"); // RULE isr_slow_call
    vPortFree( // RULE isr_slow_call
        pvPortMalloc(4)); // RULE isr_slow_call
    snprintf(text, 4, "a");
    ESP_EARLY_LOGI(TAG, "x");
    ESP_DRAM_LOGE(TAG, "x");
}
void loop(void) { delay(10); printf("a"); HAL_Delay(5); }
