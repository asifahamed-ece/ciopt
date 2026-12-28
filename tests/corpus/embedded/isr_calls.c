// Calls that need their FromISR version, in handlers known by name.
void USART1_IRQHandler(void)
{
    char c = 0;
    xQueueSend(rx_queue, &c, 0); // RULE isr_unsafe_call: USART1_IRQHandler -> xQueueSend
    if (xQueueReceive(rx_queue, &c, 0) == pdTRUE) c++; // RULE isr_unsafe_call
    xTaskNotifyGive(worker); // RULE isr_unsafe_call
    vTaskResume(worker); // RULE isr_unsafe_call
    xTaskCreatePinnedToCore(task, "t", 1024, NULL, 1, NULL, 0); // RULE isr_unsafe_call
    xQueueSendFromISR(rx_queue, &c, NULL);
    vTaskNotifyGiveFromISR(worker, NULL);
}

void SysTick_Handler(void) { vTaskDelay(1); } // RULE isr_unsafe_call: SysTick_Handler -> vTaskDelay

void HAL_GPIO_EXTI_Callback(uint16_t pin)
{
    if (pin == BUTTON) xEventGroupSetBits(events, 1); // RULE isr_unsafe_call
    (void)xSemaphoreGive(ready); // RULE isr_unsafe_call
}

// These run in a task, or only store a callback
void HAL_ETH_RxAllocateCallback(uint8_t **buff) { *buff = pvPortMalloc(1536); }
void HAL_UART_AbortCpltCallback(UART_HandleTypeDef *h) { xSemaphoreGive(ready); }
int HAL_UART_RegisterCallback(UART_HandleTypeDef *h) { printf("x"); return 0; }
void worker_task(void *arg) { for (;;) { xQueueReceive(rx_queue, arg, portMAX_DELAY); vTaskDelay(1); } }
void timer_callback(TimerHandle_t t) { xQueueSend(rx_queue, &t, 0); }
void start(void) { xTimerCreate("t", 10, pdTRUE, 0, timer_callback); }

// Critical sections use the same function on some ports
void TIM2_IRQHandler(void) { taskENTER_CRITICAL(); ticks++; taskEXIT_CRITICAL(); }
