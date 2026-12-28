// Every call that has no place in an interrupt.
void EXTI0_IRQHandler(void)
{
    vTaskDelay(h); // RULE isr_unsafe_call // SUGGESTS Wake a task from the interrupt and wait there
    vTaskDelayUntil(h); // RULE isr_unsafe_call // SUGGESTS Wake a task from the interrupt and wait there
    xTaskDelayUntil(h); // RULE isr_unsafe_call // SUGGESTS Wake a task from the interrupt and wait there
    xTaskAbortDelay(h); // RULE isr_unsafe_call // SUGGESTS Wake a task from the interrupt and make this call
    ulTaskNotifyTake(h); // RULE isr_unsafe_call // SUGGESTS Wake a task from the interrupt and wait there
    ulTaskNotifyTakeIndexed(h); // RULE isr_unsafe_call // SUGGESTS Wake a task from the interrupt and wait there
    xTaskNotifyWait(h); // RULE isr_unsafe_call // SUGGESTS Wake a task from the interrupt and wait there
    xTaskNotifyWaitIndexed(h); // RULE isr_unsafe_call // SUGGESTS Wake a task from the interrupt and wait there
    xEventGroupWaitBits(h); // RULE isr_unsafe_call // SUGGESTS Wake a task from the interrupt and wait there
    xEventGroupSync(h); // RULE isr_unsafe_call // SUGGESTS Wake a task from the interrupt and wait there
    vTaskSuspend(h); // RULE isr_unsafe_call // SUGGESTS Wake a task from the interrupt and make this call
    vTaskSuspendAll(h); // RULE isr_unsafe_call // SUGGESTS taskENTER_CRITICAL_FROM_ISR()
    xTaskResumeAll(h); // RULE isr_unsafe_call // SUGGESTS taskEXIT_CRITICAL_FROM_ISR()
    vTaskDelete(h); // RULE isr_unsafe_call // SUGGESTS Wake a task from the interrupt and make this call
    xQueueReset(h); // RULE isr_unsafe_call // SUGGESTS Wake a task from the interrupt and make this call
    vTaskPrioritySet(h); // RULE isr_unsafe_call // SUGGESTS Wake a task from the interrupt and make this call
    xTaskCreate(h); // RULE isr_unsafe_call // SUGGESTS Create it in a task
    xTaskCreatePinnedToCore(h); // RULE isr_unsafe_call // SUGGESTS Create it in a task
    xQueueCreate(h); // RULE isr_unsafe_call // SUGGESTS Create it in a task
    xQueueCreateStatic(h); // RULE isr_unsafe_call // SUGGESTS Create it in a task
    xSemaphoreCreateBinary(h); // RULE isr_unsafe_call // SUGGESTS Create it in a task
    xTimerCreate(h); // RULE isr_unsafe_call // SUGGESTS Create it in a task
    xTimerDelete(h); // RULE isr_unsafe_call // SUGGESTS Wake a task from the interrupt and make this call
    vQueueDelete(h); // RULE isr_unsafe_call // SUGGESTS Wake a task from the interrupt and make this call
    vSemaphoreDelete(h); // RULE isr_unsafe_call // SUGGESTS Wake a task from the interrupt and make this call
    vEventGroupDelete(h); // RULE isr_unsafe_call // SUGGESTS Wake a task from the interrupt and make this call
    xStreamBufferReset(h); // RULE isr_unsafe_call // SUGGESTS xStreamBufferResetFromISR()
    xMessageBufferReset(h); // RULE isr_unsafe_call // SUGGESTS xMessageBufferResetFromISR()
    osDelay(h); // RULE isr_unsafe_call // SUGGESTS Wake a task from the interrupt and wait there
    osDelayUntil(h); // RULE isr_unsafe_call // SUGGESTS Wake a task from the interrupt and wait there
    osThreadFlagsWait(h); // RULE isr_unsafe_call // SUGGESTS Wake a task from the interrupt and wait there
    osTimerStart(h); // RULE isr_unsafe_call // SUGGESTS Wake a task from the interrupt and make this call
    osTimerStop(h); // RULE isr_unsafe_call // SUGGESTS Wake a task from the interrupt and make this call
    osThreadNew(h); // RULE isr_unsafe_call // SUGGESTS Create it in a task
    osThreadYield(h); // RULE isr_unsafe_call // SUGGESTS Remove it
    osSemaphoreAcquire(h, 10); // RULE isr_unsafe_call // SUGGESTS Use a timeout of 0.
    osSemaphoreAcquire(h, 0);
    osSemaphoreAcquire(h, wait);
    osMessageQueuePut(h, 1, 1, 10); // RULE isr_unsafe_call // SUGGESTS Use a timeout of 0.
    osMessageQueuePut(h, 1, 1, 0);
    osMessageQueuePut(h, 1, 1, wait);
    osMessageQueueGet(h, 1, 1, 10); // RULE isr_unsafe_call // SUGGESTS Use a timeout of 0.
    osMessageQueueGet(h, 1, 1, 0);
    osMessageQueueGet(h, 1, 1, wait);
    osEventFlagsWait(h, 1, 1, 10); // RULE isr_unsafe_call // SUGGESTS Use a timeout of 0.
    osEventFlagsWait(h, 1, 1, 0);
    osEventFlagsWait(h, 1, 1, wait);
    HAL_Delay(h); // RULE isr_slow_call // SUGGESTS outside the interrupt
    delay(h); // RULE isr_slow_call // SUGGESTS outside the interrupt
    sleep_ms(h); // RULE isr_slow_call // SUGGESTS outside the interrupt
    sleep_us(h); // RULE isr_slow_call // SUGGESTS outside the interrupt
    printf(h); // RULE isr_slow_call // SUGGESTS Print outside the interrupt
    fprintf(h); // RULE isr_slow_call // SUGGESTS Print outside the interrupt
    vprintf(h); // RULE isr_slow_call // SUGGESTS Print outside the interrupt
    puts(h); // RULE isr_slow_call // SUGGESTS Print outside the interrupt
    putchar(h); // RULE isr_slow_call // SUGGESTS Print outside the interrupt
    malloc(h); // RULE isr_slow_call // SUGGESTS allocated beforehand
    calloc(h); // RULE isr_slow_call // SUGGESTS allocated beforehand
    realloc(h); // RULE isr_slow_call // SUGGESTS allocated beforehand
    pvPortMalloc(h); // RULE isr_slow_call // SUGGESTS allocated beforehand
    free(h); // RULE isr_slow_call // SUGGESTS Free the memory outside
    vPortFree(h); // RULE isr_slow_call // SUGGESTS Free the memory outside
    ESP_LOGE(h); // RULE isr_slow_call // SUGGESTS ESP_EARLY_LOGE()
    ESP_LOGW(h); // RULE isr_slow_call // SUGGESTS ESP_EARLY_LOGW()
    ESP_LOGI(h); // RULE isr_slow_call // SUGGESTS ESP_EARLY_LOGI()
    ESP_LOGD(h); // RULE isr_slow_call // SUGGESTS ESP_EARLY_LOGD()
    ESP_LOGV(h); // RULE isr_slow_call // SUGGESTS ESP_EARLY_LOGV()
    uxTaskGetNumberOfTasks();
    xTaskGetTickCount();
    xTaskGetSchedulerState();
}
void PendSV_Handler(void) { osDelay(1); } // RULE isr_unsafe_call
void SVC_Handler(void) { osDelay(1); } // RULE isr_unsafe_call
void HAL_ETH_RxLinkCallback(void) { osDelay(1); }
void HAL_ETH_TxFreeCallback(void) { osDelay(1); }
void HAL_ETH_TxPtpCallback(void) { osDelay(1); }
